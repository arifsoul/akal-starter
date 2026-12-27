#!/usr/bin/env python3
"""
Akal-1B + RAG WhatsApp CS Webhook Bridge for GOWA (go-whatsapp-web-multidevice).
Implements the Akal-1B CS Standard:
1. Positive System Prompt (avoids false refusals on 1B models)
2. Hybrid RAG with Indonesian CS synonym expansion (rag_cs.py)
3. Deterministic post-processing (_clean_cs_reply) for natural human-like replies

Supports both llama.cpp (OpenAI-compatible :8085) and Ollama (:11434/v1/chat/completions).
"""

import json
import logging
import os
import re
import threading
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from rag_cs import KnowledgeBase

BRIDGE_HOST = os.environ.get("BRIDGE_HOST", "127.0.0.1")
BRIDGE_PORT = int(os.environ.get("BRIDGE_PORT", "8090"))
GOWA_BASE_URL = os.environ.get("GOWA_BASE_URL", "http://127.0.0.1:3001").rstrip("/")
LLM_CHAT_URL = os.environ.get("LLM_CHAT_URL", "http://127.0.0.1:8085/v1/chat/completions")
LLM_MODEL = os.environ.get("LLM_MODEL", "akal-1b")
STORE_NAME = os.environ.get("STORE_NAME", "PT Nusantara Jaya Mandiri (NJM Store)")
MAX_HISTORY_TURNS = 4

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(message)s",
)
logger = logging.getLogger("akal-cs-wa")

KB = KnowledgeBase()
_USER_STATE_LOCK = threading.Lock()
_USER_HISTORY: dict[str, list[dict[str, str]]] = {}
_SEEN_MSG_IDS: set[str] = set()


def _extract_incoming(data: dict) -> tuple[str, str, str, str, bool]:
    """Extract (msg_id, chat_jid, text, device_id, from_me) across GOWA payload formats."""
    event = str(data.get("event") or "").lower()
    if event and event not in ("message", "message.upsert"):
        return "", "", "", "", True

    payload = data.get("payload") if isinstance(data.get("payload"), dict) else data
    device_id = str(data.get("device_id") or payload.get("device_id") or "").strip()

    from_me = bool(
        payload.get("is_from_me")
        or payload.get("from_me")
        or data.get("is_from_me")
        or False
    )
    msg_id = str(payload.get("id") or payload.get("message_id") or "").strip()

    chat_jid = str(
        payload.get("chat_id")
        or payload.get("from")
        or data.get("from")
        or ""
    ).strip()

    if not chat_jid or chat_jid == "status@broadcast" or chat_jid.endswith("@g.us"):
        return msg_id, "", "", device_id, True

    text = ""
    if isinstance(payload.get("body"), str):
        text = payload["body"]
    elif isinstance(payload.get("text"), str):
        text = payload["text"]
    elif isinstance(payload.get("message"), dict):
        text = str(
            payload["message"].get("text")
            or payload["message"].get("conversation")
            or ""
        )
    elif isinstance(payload.get("message"), str):
        text = payload["message"]

    return msg_id, chat_jid, text.strip(), device_id, from_me


def _clean_cs_reply(reply: str) -> str:
    """Strip robotic RAG meta-prefixes so CS replies sound natural and human."""
    patterns = [
        r"(?i)^(halo[!,.]?\s*)?berdasarkan\s+(informasi\s+)?(di\s+dalam\s+)?(referensi\s+toko|data\s+toko|catatan\s+internal|dokumen|data\s+yang\s+tersedia)[,:]?\s*",
        r"(?i)^(halo[!,.]?\s*)?menurut\s+(informasi\s+)?(referensi\s+toko|catatan\s+internal|dokumen|data)[,:]?\s*",
        r"(?i)^(halo[!,.]?\s*)?dari\s+(informasi\s+)?(referensi\s+toko|catatan\s+internal|dokumen)[,:]?\s*",
    ]
    cleaned = reply.strip()
    for pat in patterns:
        m = re.match(pat, cleaned)
        if m:
            greeting = (m.group(1) or "").strip()
            rest = cleaned[m.end():].lstrip()
            if rest:
                rest = rest[0].upper() + rest[1:]
            cleaned = f"{greeting} {rest}".strip() if greeting else rest
    return cleaned


def call_akal_cs_rag(prompt: str, history: list[dict[str, str]]) -> str:
    docs = KB.search(prompt, top_k=4)
    context_text = "\n\n".join(d["text"] for d in docs)

    # Standard Akal-1B Positive System Prompt (no negative refusal traps)
    system_prompt = (
        f"Kamu adalah CS ramah dari {STORE_NAME}. "
        "Jawab pertanyaan pelanggan dalam Bahasa Indonesia yang jelas, ramah, dan langsung ke inti "
        "menggunakan informasi pada REFERENSI TOKO yang diberikan. "
        "Sebutkan nama produk beserta harganya jika pelanggan menanyakan produk atau jualan."
    )

    messages = [{"role": "system", "content": system_prompt}]
    for h in history[-(MAX_HISTORY_TURNS * 2) :]:
        messages.append({"role": h["role"], "content": h["content"]})

    user_with_context = (
        f"REFERENSI TOKO:\n{context_text}\n\n"
        f"PERTANYAAN PELANGGAN:\n{prompt[:1000]}\n\n"
        "JAWABAN CS:"
    )
    messages.append({"role": "user", "content": user_with_context})

    body = json.dumps(
        {
            "model": LLM_MODEL,
            "messages": messages,
            "temperature": 0.2,
            "max_tokens": 350,
            "stream": False,
        }
    ).encode("utf-8")
    req = urllib.request.Request(
        LLM_CHAT_URL,
        data=body,
        headers={"Content-Type": "application/json", "Accept": "application/json"},
        method="POST",
    )
    try:
        with urllib.request.urlopen(req, timeout=120) as resp:
            res = json.loads(resp.read().decode("utf-8", errors="ignore"))
            reply = (
                res.get("choices", [{}])[0]
                .get("message", {})
                .get("content", "")
                .strip()
            )
            reply = _clean_cs_reply(reply)
            return reply or "Maaf kak, sistem CS sedang memproses ulang. Bisa diulangi?"
    except Exception as exc:
        logger.exception("Failed calling Akal CS LLM: %s", exc)
        return "⚠️ Maaf kak, server CS lokal belum merespons. Coba beberapa saat lagi ya."


def _send_gowa_message(chat_jid: str, message: str, device_id: str = "") -> None:
    payload = {"phone": chat_jid, "message": message}
    headers = {"Content-Type": "application/json"}
    if device_id:
        headers["X-Device-Id"] = device_id
    req = urllib.request.Request(
        f"{GOWA_BASE_URL}/send/message",
        data=json.dumps(payload).encode("utf-8"),
        headers=headers,
        method="POST",
    )
    try:
        with urllib.request.urlopen(req, timeout=30) as resp:
            logger.info("Sent WA reply to %s (HTTP %s)", chat_jid, resp.status)
    except Exception as exc:
        logger.exception("Failed sending WA message to %s: %s", chat_jid, exc)


def _process_message(chat_jid: str, text: str, device_id: str) -> None:
    lower = text.lower().strip()
    if lower in ("/reset", "/clear"):
        with _USER_STATE_LOCK:
            _USER_HISTORY.pop(chat_jid, None)
        _send_gowa_message(chat_jid, "🔄 Riwayat percakapan CS telah direset.", device_id)
        return

    if lower == "/reload":
        count = KB.reload()
        _send_gowa_message(
            chat_jid,
            f"📚 Knowledge Base CS berhasil dimuat ulang ({count} bagian dokumen terindeks).",
            device_id,
        )
        return

    if lower == "/help":
        _send_gowa_message(
            chat_jid,
            f"🤖 *CS Otomatis {STORE_NAME} (Akal-1B + RAG)*\n"
            "Kirim pertanyaan produk, harga, ongkir, atau garansi langsung di chat ini.\n\n"
            "Perintah:\n"
            "• `/reload` — Muat ulang dokumen di folder knowledge/\n"
            "• `/reset` — Hapus riwayat obrolan",
            device_id,
        )
        return

    with _USER_STATE_LOCK:
        history = list(_USER_HISTORY.get(chat_jid, []))

    logger.info("Incoming WA [%s]: %s", chat_jid, text[:120])
    reply = call_akal_cs_rag(text, history=history)

    with _USER_STATE_LOCK:
        hist = _USER_HISTORY.setdefault(chat_jid, [])
        hist.append({"role": "user", "content": text})
        hist.append({"role": "assistant", "content": reply})
        if len(hist) > MAX_HISTORY_TURNS * 2:
            _USER_HISTORY[chat_jid] = hist[-(MAX_HISTORY_TURNS * 2) :]

    _send_gowa_message(chat_jid, reply, device_id)


class WebhookHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/health":
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.end_headers()
            self.wfile.write(
                json.dumps(
                    {
                        "status": "ok",
                        "kb_chunks": len(KB.chunks),
                        "llm_chat_url": LLM_CHAT_URL,
                    }
                ).encode()
            )
            return
        self.send_response(404)
        self.end_headers()

    def do_POST(self):
        if self.path != "/webhook":
            self.send_response(404)
            self.end_headers()
            return

        length = int(self.headers.get("Content-Length", 0) or 0)
        raw = self.rfile.read(length).decode("utf-8", errors="ignore")
        try:
            data = json.loads(raw) if raw else {}
        except Exception:
            data = {}

        msg_id, chat_jid, text, device_id, from_me = _extract_incoming(data)
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.end_headers()
        self.wfile.write(b'{"status":"received"}')

        if from_me or not chat_jid or not text:
            return

        if msg_id:
            with _USER_STATE_LOCK:
                if msg_id in _SEEN_MSG_IDS:
                    return
                _SEEN_MSG_IDS.add(msg_id)
                if len(_SEEN_MSG_IDS) > 2000:
                    _SEEN_MSG_IDS.clear()

        threading.Thread(
            target=_process_message,
            args=(chat_jid, text, device_id),
            daemon=True,
        ).start()

    def log_message(self, format, *args):
        return


if __name__ == "__main__":
    server = ThreadingHTTPServer((BRIDGE_HOST, BRIDGE_PORT), WebhookHandler)
    logger.info(
        "Akal-CS WA Bridge listening on http://%s:%s/webhook (kb_chunks=%s, llm=%s)",
        BRIDGE_HOST,
        BRIDGE_PORT,
        len(KB.chunks),
        LLM_CHAT_URL,
    )
    server.serve_forever()
