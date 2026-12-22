# SPDX-License-Identifier: AGPL-3.0-or-later
"""RWKV-7 piano (Hermes Reisner) as an improvising engine: a recurrent model, so a piece may last as long as wanted.
Every 5 s it is told the density and the loudness of the 5 s that come: the window's settings, as they are then."""
import os
import sys

from pianoforge_improviser import run

FILES = sys.argv[1]
sys.path.insert(0, os.path.join(FILES, "code"))
PROMPT_SECONDS, PROMPT_WORDS = 30, 260  # some 6 s to read, at 40 words per second


def load(session):
    session.status("Loading the model...")
    import numpy as np
    import torch
    from ariautils.tokenizer import AbsTokenizer
    from rwkv7_step import RWKV7Cfg, RWKV7Step
    from safetensors import safe_open
    from safetensors.torch import load_file
    from vocab import Vocab
    # Half the machine at most: the piano's own sound needs the rest.
    torch.set_num_threads(max(1, min(4, (os.cpu_count() or 2) // 3)))
    weights = os.path.join(FILES, "model.safetensors")
    with safe_open(weights, "pt") as f:
        meta = f.metadata()
    voc = Vocab(os.path.join(FILES, "code", "vocab_map.npy"))
    model = RWKV7Step(RWKV7Cfg(d=int(meta["d"]), L=int(meta["L"]), vocab=voc.size))
    model.load_fla_state_dict(load_file(weights))
    model.eval()
    tk = AbsTokenizer()
    # Never drawn: what is no music, and what the model never saw.
    mask = torch.full((voc.size,), float("-inf"))
    mask[:voc.n_used] = 0
    for i, word in enumerate(tk.vocab):
        if voc.vmap[i] >= 0 and (word in ("<E>", "<S>", "<P>", "<U>") or (isinstance(word, tuple) and word[0] == "prefix")):
            mask[int(voc.vmap[i])] = float("-inf")
    return np, torch, model, voc, tk, mask


def play(session, loaded, start):
    from aria_notes import STEP, Reader, prompt_words
    from vocab import aria_tables, levels
    np, torch, model, voc, tk, mask = loaded
    torch.manual_seed(start.seed)
    ident = lambda word: int(voc.vmap[tk.tok_to_id[word]])
    next_step = ident("<T>")

    def controls(ending):
        if ending:
            return voc.density(1), voc.loudness(0)
        c = session.controls  # up to 14 notes per second or so (level 6), and every loudness
        return voc.density(min(6, 1 + int(c["density"] * 6))), voc.loudness(min(4, int(c["loudness"] * 5)))

    seconds = PROMPT_SECONDS
    words = prompt_words(tk, start, seconds, whole=True)[0]
    while len(words) > PROMPT_WORDS and seconds > 10:
        seconds -= 5
        words = prompt_words(tk, start, seconds, whole=True)[0]
    if words:
        raw = np.asarray([tk.tok_to_id[w] for w in words], dtype=np.int64)
        raw = raw[voc.vmap[raw] >= 0]
        at, density, loudness = levels(raw, *aria_tables(tk))
        feed = voc.insert_controls(raw, voc.density(density), voc.loudness(loudness), at)[0].tolist()
        feed[-2:] = controls(False)  # the words end with a step: the new music's
    else:
        feed = [ident(("prefix", "instrument", "piano")), ident("<S>")]
    reader = Reader(session, 0.0)

    state = model.zero_state()

    def step(token):
        nonlocal state
        logits, *state = model(torch.tensor([[token]]), *state)
        return logits[0]

    with torch.inference_mode():
        for i, token in enumerate(feed):
            if i % 16 == 0 and not session.wants(0.0):
                return
            logits = step(token)
        closing = None  # the step the last bars end with
        while session.wants(reader.time):
            temperature = 0.85 + 0.3 * session.controls["variety"]
            p = torch.softmax(logits / temperature + mask, -1)
            sp, si = p.sort(descending=True)
            sp = sp * (sp.cumsum(-1) - sp < 0.95)
            token = int(si[torch.multinomial(sp / sp.sum(), 1)])
            if closing is not None and token == next_step:
                return
            reader.add(tk.vocab[int(voc.aria_of[token])])
            logits = step(token)
            if token == next_step:
                closing = True if session.finishing else None
                for control in controls(closing):
                    logits = step(control)


if __name__ == "__main__":
    run(load, play)
