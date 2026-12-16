/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _  | | ___
 * | || || |/ _  | | | | / _  |/ | | |/ _ \
 * | || || ( ( | | ( ( | ( (| | ( (| | |_| |
 * |_||_||_|\_||_|\_||_|\___/_|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "malvado/storage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    MvStorageConfig config = {"org.malvado.high-scores", NULL, NULL};
    const char *override = getenv("MALVADO_STORAGE_DIR");
    if (override != NULL) config.directory = override;
    MvStorage *storage = NULL;
    MvStorageStatus status = mv_storage_create(&config, &storage);
    if (status != MV_STORAGE_OK) {
        fprintf(stderr, "Storage setup failed: %s\n", mv_storage_status_message(status));
        return 1;
    }

    uint8_t *bytes = NULL;
    size_t length = 0;
    status = mv_storage_read(storage, "highscores.txt", &bytes, &length);
    if (status == MV_STORAGE_MISSING) {
        puts("No score file yet.");
    } else if (status != MV_STORAGE_OK) {
        fprintf(stderr, "Storage read failed: %s\n", mv_storage_status_message(status));
        mv_storage_destroy(storage);
        return 1;
    } else {
        const char expected[] = "Ada 1200\n";
        if (length != sizeof(expected) - 1 || memcmp(bytes, expected, length) != 0) {
            puts("Invalid score text; leaving it unchanged.");
            mv_storage_free(bytes);
            mv_storage_destroy(storage);
            return 0;
        }
        printf("Previous score: %.*s", (int)length, (const char *)bytes);
        mv_storage_free(bytes);
    }

    const char score[] = "Ada 1200\n";
    status = mv_storage_write(storage, "highscores.txt", score, sizeof(score) - 1);
    if (status != MV_STORAGE_OK) {
        fprintf(stderr, "Storage write failed: %s\n", mv_storage_status_message(status));
        mv_storage_destroy(storage);
        return 1;
    }
    puts("Saved Ada 1200.");
    mv_storage_destroy(storage);
    return 0;
}
