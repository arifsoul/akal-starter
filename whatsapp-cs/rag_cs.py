"""
Lightweight, zero-dependency Hybrid RAG retriever (TF-IDF + Indonesian CS synonym expansion)
for Akal-1B Customer Service & Business Info starter.
Automatically indexes all .md and .txt files in ./knowledge/.
"""

import difflib
import math
import os
import re
from collections import Counter

KNOWLEDGE_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "knowledge")

_STOPWORDS = {
    "yang", "dan", "di", "ke", "dari", "untuk", "dengan", "atau", "ini", "itu",
    "ada", "apa", "apakah", "berapa", "bagaimana", "gimana", "bisa", "ya", "kak",
    "min", "gan", "saya", "aku", "kami", "kita", "anda", "kamu", "nya",
    "the", "is", "are", "for", "and", "or", "to", "in", "of", "a",
}

_SYNONYMS = {
    "jualan": ["produk", "daftar", "harga", "unggulan"],
    "jual": ["produk", "daftar", "harga", "unggulan"],
    "barang": ["produk", "daftar", "harga"],
    "katalog": ["produk", "daftar", "harga"],
    "aja": ["daftar", "produk"],
    "beli": ["order", "harga", "pembayaran"],
    "pesan": ["order", "format", "pembayaran"],
    "ongkir": ["pengiriman", "gratis", "ekspedisi"],
    "kirim": ["pengiriman", "estimasi", "same-day"],
    "rusak": ["garansi", "tukar"],
    "alamat": ["kantor", "lokasi", "sudirman", "jakarta"],
    "toko": ["kantor", "alamat", "lokasi"],
    "tokonya": ["kantor", "alamat", "lokasi"],
    "lokasi": ["alamat", "kantor"],
    "dimana": ["alamat", "kantor", "lokasi"],
}


def _tokenize(text: str) -> list[str]:
    tokens = re.findall(r"[a-z0-9@+]+", text.lower())
    return [t for t in tokens if len(t) > 1 and t not in _STOPWORDS]


def _expand_query_tokens(tokens: list[str], vocab: set[str] | None = None) -> list[str]:
    expanded = []
    search_pool = list((vocab or set()) | set(_SYNONYMS.keys()))
    for t in tokens:
        expanded.append(t)
        if t in _SYNONYMS:
            expanded.extend(_SYNONYMS[t])
        elif search_pool and (not vocab or t not in vocab):
            close = difflib.get_close_matches(t, search_pool, n=1, cutoff=0.75)
            if close:
                matched = close[0]
                expanded.append(matched)
                if matched in _SYNONYMS:
                    expanded.extend(_SYNONYMS[matched])
    return expanded


class KnowledgeBase:
    def __init__(self, knowledge_dir: str = KNOWLEDGE_DIR):
        self.knowledge_dir = knowledge_dir
        self.chunks: list[dict[str, str]] = []
        self.idf: dict[str, float] = {}
        self.chunk_tfs: list[Counter] = []
        self.reload()

    def reload(self) -> int:
        self.chunks = []
        if not os.path.isdir(self.knowledge_dir):
            return 0

        for fname in sorted(os.listdir(self.knowledge_dir)):
            if not fname.lower().endswith((".md", ".txt")):
                continue
            fpath = os.path.join(self.knowledge_dir, fname)
            try:
                with open(fpath, "r", encoding="utf-8", errors="ignore") as f:
                    content = f.read()
            except Exception:
                continue

            sections = re.split(r"\n(?=#{1,3}\s)", content.strip())
            for sec in sections:
                sec = sec.strip()
                if not sec:
                    continue
                if len(sec) <= 900:
                    self.chunks.append({"source": fname, "text": sec})
                else:
                    paras = [p.strip() for p in sec.split("\n\n") if p.strip()]
                    buf = ""
                    for p in paras:
                        if len(buf) + len(p) + 2 > 800 and buf:
                            self.chunks.append({"source": fname, "text": buf})
                            buf = p
                        else:
                            buf = f"{buf}\n\n{p}" if buf else p
                    if buf:
                        self.chunks.append({"source": fname, "text": buf})

        df: Counter = Counter()
        self.chunk_tfs = []
        for ch in self.chunks:
            toks = _tokenize(ch["text"])
            tf = Counter(toks)
            self.chunk_tfs.append(tf)
            for t in tf.keys():
                df[t] += 1

        n_docs = max(len(self.chunks), 1)
        self.idf = {t: math.log((n_docs + 1) / (freq + 1)) + 1.0 for t, freq in df.items()}
        return len(self.chunks)

    def search(self, query: str, top_k: int = 3) -> list[dict[str, str]]:
        if not self.chunks:
            return []
        q_toks = _expand_query_tokens(_tokenize(query), set(self.idf.keys()))
        if not q_toks:
            return self.chunks[:top_k]

        q_tf = Counter(q_toks)
        scored: list[tuple[float, int]] = []
        for idx, tf in enumerate(self.chunk_tfs):
            if not tf:
                continue
            score = 0.0
            for t, q_count in q_tf.items():
                if t in tf:
                    score += (1.0 + math.log(tf[t])) * self.idf.get(t, 1.0) * q_count
            if score > 0:
                norm = math.sqrt(sum(tf.values()) + 1.0)
                scored.append((score / norm, idx))

        scored.sort(key=lambda x: x[0], reverse=True)
        results = [self.chunks[idx] for _, idx in scored[:top_k]]
        if not results:
            return self.chunks[:min(2, len(self.chunks))]
        return results
