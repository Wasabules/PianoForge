# SPDX-License-Identifier: AGPL-3.0-or-later
"""Aria (EleutherAI) as an improvising engine: its weights for continuations, its own network code, on an NVIDIA card.
Its memory holds some 3000 words, two to four minutes of music: once full, it is read again from the last minute."""
import json
import os
import sys

from pianoforge_improviser import run

FILES = sys.argv[1]
PROMPT_SECONDS, WINDOW, KEPT = 40, 3072, 1000


def load(session):
    session.status("Loading the model...")
    import aria.inference.model_cuda as network
    import torch
    from aria.model import ModelConfig
    from ariautils.tokenizer import AbsTokenizer
    from safetensors.torch import load_file
    if not torch.cuda.is_available():
        raise RuntimeError("Aria needs an NVIDIA graphics card (CUDA), and none was found")
    # bfloat16 only where the card computes it itself (a GTX 16 emulates it).
    dtype = torch.bfloat16 if torch.cuda.is_bf16_supported(including_emulation=False) else torch.float16
    filled = [0]

    def update(cache, input_pos, k_val, v_val):  # only what is filled is attended to (the original masks its whole length)
        cache.k_cache[:, :, input_pos] = k_val
        cache.v_cache[:, :, input_pos] = v_val
        return cache.k_cache[:, :, :filled[0]], cache.v_cache[:, :, :filled[0]]

    network.KVCache.update = update
    tk = AbsTokenizer()
    with open(os.path.join(FILES, "medium.json"), encoding="utf-8") as f:
        config = ModelConfig(**json.load(f))
    config.set_vocab_size(tk.vocab_size)
    with torch.device("meta"):
        model = network.TransformerLM(config)
    weights = {k: v.to(dtype) for k, v in load_file(os.path.join(FILES, "model.safetensors")).items()}
    model.load_state_dict(weights, strict=False, assign=True)
    model = model.cuda().eval()
    with torch.inference_mode():
        model.setup_cache(batch_size=1, max_seq_len=WINDOW, dtype=dtype)

    def forward(tokens, begin):
        inner, end = model.model, begin + len(tokens)
        filled[0] = end
        position = torch.arange(begin, end, device="cuda")
        mask = inner.causal_mask[position][None, None, :, :end] if len(tokens) > 1 else None
        x = inner.tok_embeddings(torch.tensor([tokens], device="cuda"))
        for layer in inner.encode_layers:
            x = layer(x, position, inner.freqs_cis[position], mask)
        return model.lm_head(inner.out_layer_norm(x[:, -1]))[0].float()

    return torch, tk, forward


def play(session, loaded, start):
    from aria_notes import STEP, Reader, prompt_words
    torch, tk, forward = loaded
    torch.manual_seed(start.seed)
    words, last_step, length = prompt_words(tk, start, PROMPT_SECONDS)
    if not words:
        raise ValueError("Aria continues something: play a few bars first, or open a MIDI file")
    ident = tk.tok_to_id
    head = [ident[("prefix", "instrument", "piano")], ident["<S>"]]
    history = [ident[w] for w in words]
    history = history[history.index(ident["<S>"]) + 1:] if ident["<S>"] in history else history
    ends, closes = ident["<E>"], ident["<D>"]  # the end, and "it ends soon"
    banned = [i for i, w in enumerate(tk.vocab) if w in ("<S>", "<P>", "<U>") or (isinstance(w, tuple) and w[0] not in ("piano", "onset", "dur"))]
    reader = Reader(session, last_step - length)
    sequence, closing, finite = head + history, False, True
    with torch.inference_mode():
        logits = forward(sequence, 0)
        while session.wants(reader.time):
            if not torch.isfinite(logits).all():
                raise ArithmeticError("the model gave no number on this graphics card")
            whole = isinstance(tk.vocab[sequence[-1]], str) or tk.vocab[sequence[-1]][0] == "dur"
            if session.finishing and not closing and whole:
                closing, token = True, closes
            else:
                logits[banned] = -1e9
                logits[closes] = -1e9
                if not closing:
                    logits[ends] = -1e9
                p = torch.softmax(logits / (0.85 + 0.2 * session.controls["variety"]), -1)
                p[p < 0.035 * p.max()] = 0
                token = int(torch.multinomial(p, 1))
            if token == ends:
                return
            if token != closes:
                reader.add(tk.vocab[token])
            sequence.append(token)
            if len(sequence) >= WINDOW:  # full: read again from a step among the last words
                cut = next((i for i in range(len(sequence) - KEPT, len(sequence)) if sequence[i] == ident["<T>"]), len(sequence) - KEPT) + 1
                sequence = head + sequence[cut:]
                logits = forward(sequence, 0)
            else:
                logits = forward([token], len(sequence) - 1)


if __name__ == "__main__":
    run(load, play)
