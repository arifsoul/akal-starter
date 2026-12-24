#!/usr/bin/env python3
"""Skrip CLI Praktis RAG Offline — Akal-Embed-Indo + Akal-1B.

Contoh penggunaan:
  python rag_cli.py --doc contoh_dokumen/panduan_umkm.txt --q "Apa syarat retur?"
  python rag_cli.py --doc ./contoh_dokumen
"""

from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np
from huggingface_hub import hf_hub_download
from llama_cpp import Llama

from app import (
    CHAT_FILE,
    CHAT_REPO,
    EMBED_FILE,
    EMBED_REPO,
    chunk_text,
    extract_text_from_bytes,
    resolve_threads,
)

SUPPORTED_EXTS = {".txt", ".md", ".pdf"}


def load_documents(target: Path) -> list[tuple[str, str]]:
    """Baca satu file atau seluruh file .txt/.md/.pdf dalam folder."""
    files = [target] if target.is_file() else sorted(
        p for p in target.rglob("*") if p.is_file() and p.suffix.lower() in SUPPORTED_EXTS
    )
    chunks_with_src: list[tuple[str, str]] = []
    for fpath in files:
        raw = fpath.read_bytes()
        text = extract_text_from_bytes(fpath.name, raw)
        for ch in chunk_text(text):
            chunks_with_src.append((fpath.name, ch))
    return chunks_with_src


def normalize_rows(arr: np.ndarray) -> np.ndarray:
    norms = np.linalg.norm(arr, axis=1, keepdims=True)
    norms = np.where(norms == 0, 1.0, norms)
    return arr / norms


def embed_vector(embedder: Llama, text: str) -> np.ndarray:
    raw = embedder.embed(text)
    vec = np.array(raw[0] if raw and isinstance(raw[0], list) else raw, dtype=np.float32)
    norm = float(np.linalg.norm(vec))
    return vec / norm if norm > 0 else vec


def answer_question(
    question: str,
    chunks: list[tuple[str, str]],
    doc_vecs: np.ndarray,
    embedder: Llama,
    llm: Llama,
    top_k: int = 3,
    min_score: float = 0.32,
) -> tuple[str, list[tuple[str, float, str]]]:
    q_vec = embed_vector(embedder, f"query: {question}")
    sims = doc_vecs @ q_vec
    ranked = np.argsort(sims)[::-1][:top_k]

    hits = [(chunks[i][0], float(sims[i]), chunks[i][1]) for i in ranked if float(sims[i]) >= min_score]
    if not hits:
        return "Maaf, informasi yang menjawab pertanyaan tersebut tidak ditemukan di dokumen.", []

    context = "\n\n".join(f"[{src} | skor={sc:.2f}]\n{txt}" for src, sc, txt in hits)
    prompt = (
        "<start_of_turn>user\n"
        "Anda adalah asisten AI berbahasa Indonesia yang teliti.\n"
        "Jawablah pertanyaan HANYA berdasarkan KONTEKS DOKUMEN di bawah ini. "
        "Jika informasi tidak tercantum, katakan dengan jujur bahwa tidak ada di dokumen.\n\n"
        f"KONTEKS DOKUMEN:\n{context}\n\n"
        f"PERTANYAAN: {question}<end_of_turn>\n"
        "<start_of_turn>model\n"
    )
    out = llm(prompt, max_tokens=320, temperature=0.1, stop=["<end_of_turn>"])
    reply = (out["choices"][0]["text"] or "").strip()
    return reply, hits


def main() -> None:
    parser = argparse.ArgumentParser(description="CLI RAG Offline dengan Akal-1B & Akal-Embed-Indo")
    parser.add_argument("--doc", default=str(Path(__file__).parent / "contoh_dokumen"), help="Path file atau folder dokumen (.txt/.md/.pdf)")
    parser.add_argument("--q", default="", help="Pertanyaan langsung (kosongkan untuk mode interaktif)")
    parser.add_argument("--top-k", type=int, default=3, help="Jumlah potongan konteks teratas")
    args = parser.parse_args()

    target = Path(args.doc).resolve()
    if not target.exists():
        raise SystemExit(f"Path tidak ditemukan: {target}")

    chunks = load_documents(target)
    if not chunks:
        raise SystemExit(f"Tidak ada teks yang dapat dibaca dari: {target}")

    print(f"[1/3] Memuat dokumen: {len(chunks)} potongan teks dari {target.name}")
    embed_path = hf_hub_download(repo_id=EMBED_REPO, filename=EMBED_FILE)
    chat_path = hf_hub_download(repo_id=CHAT_REPO, filename=CHAT_FILE)

    threads = resolve_threads()
    print(f"[2/3] Menginisialisasi model (threads={threads}) & mengindeks vektor...")
    embedder = Llama(model_path=embed_path, embedding=True, n_ctx=512, n_threads=threads, verbose=False)
    llm = Llama(model_path=chat_path, n_ctx=2048, n_threads=threads, verbose=False)

    doc_vecs = normalize_rows(
        np.vstack([embed_vector(embedder, f"passage: {txt}") for _src, txt in chunks])
    )
    print("[3/3] Siap!\n")

    def run_once(q_text: str) -> None:
        reply, hits = answer_question(q_text, chunks, doc_vecs, embedder, llm, top_k=args.top_k)
        print("Jawaban:\n" + reply)
        if hits:
            print("\nSumber Terkait:")
            for src, sc, _ in hits:
                print(f"  • {src} (skor={sc:.3f})")
        print("-" * 60)

    if args.q.strip():
        run_once(args.q.strip())
        return

    print("Mode Interaktif RAG (ketik 'exit' untuk keluar):")
    while True:
        try:
            user_q = input("\nPertanyaan Anda > ").strip()
        except (EOFError, KeyboardInterrupt):
            break
        if not user_q or user_q.lower() in ("exit", "quit", "keluar"):
            break
        run_once(user_q)


if __name__ == "__main__":
    main()
