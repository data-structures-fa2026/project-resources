/* scan.h — GIVEN. Finds the music on disk. No data structures in here: the result is a plain C array. */
#ifndef SCAN_H
#define SCAN_H
#include <stddef.h>
#include "nava.h"
/* Recursively walks `root` (depth-first), keeps .mp3 .flac .wav files, reads ID3 tags / guesses artist+album+title
 * from the folder names. Returns a malloc'ed array of *n tracks sorted by path (YOU free it), or NULL with `err` set.
 * rootdir_out (>= 400 bytes) receives the absolute folder. t->duration_s is 0 until you probe it (see audio_probe). */
Track *scan_library(const char *root, int *n, char *rootdir_out, char *err, size_t errsz);
#endif
