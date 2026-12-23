// SPDX-License-Identifier: GPL-3.0-or-later
// Linked into a recording build of the game (docs/dev/PGO.md). The engine leaves with _Exit, which skips the profile runtime's own writing
// at exit: this writes the counts KARTRECOMP_PROFILE_WRITE_AT seconds after the start instead. Quit the game any time after that.
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int __llvm_profile_write_file(void);

static void* writer(void* seconds) {
    sleep((unsigned)(size_t)seconds);
    const int failed = __llvm_profile_write_file();
    fprintf(stderr, "write-profile: %s\n", failed ? "failed" : "written");
    return NULL;
}

__attribute__((constructor)) static void start(void) {
    const char* const at = getenv("KARTRECOMP_PROFILE_WRITE_AT");
    pthread_t thread;
    if (at && atoi(at) > 0 && pthread_create(&thread, NULL, writer, (void*)(size_t)atoi(at)) == 0) pthread_detach(thread);
}
