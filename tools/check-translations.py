#!/usr/bin/env python3
"""Verifica las traducciones de la interfaz.

- Cada texto que el código traduce (Tr("..."), T("...")), los textos de app.rc y los nombres y notas
  de las marcas tienen que estar en common/Translations.inc.
- Cada entrada tiene sus 7 traducciones y los mismos marcadores {0}, {1}, ... que el inglés.

Uso: python3 tools/check-translations.py   (sale con 1 si encuentra problemas)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STR = r'"((?:[^"\\]|\\.)*)"'

# Textos de app.rc que no se traducen (nombres propios, siglas, valores).
NOT_TRANSLATED = {"GStreamer", "FPS:", "Camera"}


def unescape(s):
    return s.replace('\\"', '"').replace("\\\\", "\\")


def load_table():
    text = (ROOT / "common" / "Translations.inc").read_text(encoding="utf-8")
    text = re.sub(r"^\s*//.*$", "", text, flags=re.M)
    entries = {}
    problems = []
    for m in re.finditer(r"\{\s*" + STR + r",\s*\{((?:\s*" + STR + r"\s*,?)*)\}\s*\}", text):
        english = unescape(m.group(1))
        texts = [unescape(t) for t in re.findall(STR, m.group(2))]
        if english in entries:
            problems.append(f"repetido: {english!r}")
        entries[english] = texts
        if len(texts) != 7 or any(not t for t in texts):
            problems.append(f"faltan traducciones ({len(texts)} de 7): {english!r}")
        marks = sorted(re.findall(r"\{\d\}", english))
        for t in texts:
            if sorted(re.findall(r"\{\d\}", t)) != marks:
                problems.append(f"marcadores distintos en {t!r} (inglés: {english!r})")
    return entries, problems


def used_strings():
    used = set()
    for folder in ("common", "config", "vcam"):
        for f in (ROOT / folder).glob("*.cpp"):
            src = f.read_text(encoding="utf-8")
            for m in re.finditer(r"\b(?:Tr|T)\(\s*" + STR, src):
                used.add((unescape(m.group(1)), f.name))
    # nombres y notas de las marcas: { "id", "nombre", "ruta", "nota" }
    settings = (ROOT / "common" / "CameraSettings.cpp").read_text(encoding="utf-8")
    for m in re.finditer(r"\{\s*" + STR + r",\s*" + STR + r",\s*" + STR + r",\s*" + STR + r"\s*\}", settings):
        used.add((unescape(m.group(4)), "marca " + m.group(1)))
        name = unescape(m.group(2))
        if re.search(r"\b(old|generic|manual)\b", name, re.I):
            used.add((name, "marca " + m.group(1)))
    rc = (ROOT / "config" / "app.rc").read_text(encoding="utf-8")
    for m in re.finditer(r"^\s*(?:CAPTION|LTEXT|RTEXT|PUSHBUTTON|DEFPUSHBUTTON|GROUPBOX|CONTROL)\s+" + STR, rc, flags=re.M):
        s = unescape(m.group(1))
        if s and s not in NOT_TRANSLATED:
            used.add((s, "app.rc"))
    return used


def main():
    entries, problems = load_table()
    for s, where in sorted(used_strings()):
        if s not in entries:
            problems.append(f"sin traducir ({where}): {s!r}")
    for p in problems:
        print(p)
    print(f"{len(entries)} textos, {len(problems)} problemas")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
