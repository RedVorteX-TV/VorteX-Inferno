#!/usr/bin/env python3
"""从统一中英表生成安卓启动界面的资源；不读取游戏文件。
Generate Android startup resources from the shared string table; no game files.
"""
import argparse
import importlib.util
from pathlib import Path
from xml.sax.saxutils import escape


def generate(output):
    dm = Path(__file__).resolve().parents[2]
    spec = importlib.util.spec_from_file_location("dm_i18n", dm / "ios/tools/dm_i18n.py")
    table = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(table)
    shared = {"dmInputTitle", "dmNameTitle", "dmNameRule", "dmQtyTitle", "dmNameBlankRandom",
              "dmNamePickIme", "dmNameTooShort", "dmNameEdge", "dmCancel", "dmConfirm", "dmTcCancel", "dmHudLife", "dmHudMana",
              "dmPauseShareLog", "dmShareLogFile"}
    rows = [r for r in table.rows() if r[0].startswith("dmAndroid") or r[0] in shared]
    # VorteX Inferno: el nombre de la app sale de DM_VORTEX_NAME (dm/host/dm_vortex_version.h), igual en todos los idiomas. ui_text.tsv no se
    # cambia para eso porque forma parte del contrato del overlay (cambiarlo obligaría a rehacer el paquete del juego).
    # VorteX Inferno: the app name comes from DM_VORTEX_NAME, the same in every language; ui_text.tsv is part of the overlay contract.
    import re
    name = re.search(r'#define DM_VORTEX_NAME "([^"]+)"', (dm / "host/dm_vortex_version.h").read_text(encoding="utf-8")).group(1)
    rows = [("dmAndroidName",) + (name,) * (len(r) - 1) if r[0] == "dmAndroidName" else r for r in rows]
    # 葡语用 values-pt（系统 pt-BR / pt-PT 都会落到这一份；项目把 pt 统一映射到原版 ptBR）
    # Portuguese goes to values-pt (both pt-BR and pt-PT systems fall back to it; the project maps every pt to the original ptBR)
    # VorteX Inferno: también español, ruso y coreano (las columnas que ya trae la tabla); lo que esté vacío sale en inglés (values).
    # VorteX Inferno: Spanish, Russian and Korean too (columns the table already has); empty cells fall back to English (values).
    for folder, column in (("values", 2), ("values-zh", 1), ("values-pt", 5), ("values-es", 3), ("values-ru", 6), ("values-ko", 7)):
        lines = ['<?xml version="1.0" encoding="utf-8"?>', '<resources>']
        for row in rows:
            if column != 2 and (len(row) <= column or not row[column].strip()):
                continue
            value = escape(row[column]).replace("\\", "\\\\").replace("'", "\\'").replace('"', '\\"').replace("\n", "\\n")
            # 多参数C格式由Java显式格式化，避免资源编译器误判非位置参数。
            # Java formats shared multi-argument C strings explicitly; skip Android's positional-format check.
            # dmShareLogFile 的两个 %@ 是 iOS 的占位符，DmActivity 按顺序换成版本与时间。
            # dmShareLogFile's two %@ are iOS placeholders; DmActivity replaces them in order with the version and the time.
            attribute = ' formatted="false"' if row[0] in {"dmHudLife", "dmHudMana", "dmAndroidHudLevel", "dmShareLogFile"} else ''
            lines.append(f'    <string name="{row[0]}"{attribute}>{value}</string>')
        lines.append('</resources>')
        directory = output / folder
        directory.mkdir(parents=True, exist_ok=True)
        (directory / "strings.xml").write_text("\n".join(lines) + "\n", encoding="utf-8")
    # VorteX Inferno: textos del launcher y de «Preparar el juego» en más idiomas (Lang.java) | launcher / setup strings (Lang.java)
    raw = output / "raw"
    raw.mkdir(parents=True, exist_ok=True)
    (raw / "launcher_text.tsv").write_bytes((dm / "android/i18n/launcher_text.tsv").read_bytes())
    # Idiomas que se pueden elegir para la app en los ajustes de Android 13+ | per-app language choices (Android 13+)
    xml = output / "xml"
    xml.mkdir(parents=True, exist_ok=True)
    tags = ["es", "en", "pt-BR", "fr", "de", "it", "ru", "pl", "ko", "ja", "zh-CN"]
    (xml / "locales_config.xml").write_text('<?xml version="1.0" encoding="utf-8"?>\n<locale-config xmlns:android="http://schemas.android.com/apk/res/android">\n'
        + "".join(f'    <locale android:name="{t}" />\n' for t in tags) + '</locale-config>\n', encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    generate(parser.parse_args().output)
