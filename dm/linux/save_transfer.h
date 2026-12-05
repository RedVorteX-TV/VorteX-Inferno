// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// Exportar / importar partidas (mismas reglas que SaveTransfer.java de Android; ver save_transfer.c)
// Save export / import (same rules as Android's SaveTransfer.java; see save_transfer.c)
#pragma once
#include <stddef.h>
#define ST_PATH 2048
enum { ST_EXPORTED = 1, ST_EXPORT_EMPTY = 2, ST_IMPORTED = 3, ST_FAILED = 5, ST_IMPORT_PARTIAL = 6 };
enum { ST_MERGE_NONE = 0, ST_MERGE_QUEUED = 1, ST_MERGE_ALREADY = 2, ST_MERGE_SAME_INSTALL = 3 };
typedef struct { int kind, merge; char added[2048], skipped[2048], err[512]; } st_result;
// save = carpeta de partidas (<DM_HOME>/save); dest_base = dónde crear save-export/; stamp = fecha-hora (AAAAMMDD-HHMMSS)
int st_export(const char *save, const char *dest_base, const char *stamp, char *where, size_t wn, char *err, size_t en);
// root = carpeta con partidas (ya resuelta con st_saves_root)
int st_import(const char *save, const char *root, st_result *r);
// La carpeta (o su única subcarpeta, la capa <fecha-hora>/ de una exportación) con partidas: 1 y la ruta en out | the folder with saves
int st_saves_root(const char *dir, char *out, size_t n);
int st_count_characters(const char *root);
int st_looks_like_saves(const char *dir);   // tiene partidas directamente dentro | has saves directly inside

