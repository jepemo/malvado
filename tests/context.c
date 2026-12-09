/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_|\_||_|_| \_/ \_||_|\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <stdlib.h>
#endif
#include "malvado/malvado.h"
#include "../src/core/game_info_packet.h"

int
main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *fixture = fopen(argv[1], "r");
    assert(fixture);
    MvContext *runner = mv_context_create(60,5);
    double elapsed, expected_dropped;
    unsigned expected_steps;
    unsigned long long expected_total;
    int rows = 0;
    while (fscanf(fixture, "%lf %u %llu %lf", &elapsed, &expected_steps,
                  &expected_total, &expected_dropped) == 4) {
        unsigned steps;
        assert(mv_context_advance(runner,elapsed,&steps) == MV_OK && steps == expected_steps);
        assert(mv_context_ticks(runner) == expected_total);
        assert(fabs(mv_context_dropped_seconds(runner)-expected_dropped) < 1e-9);
        ++rows;
    }
    assert(feof(fixture) && rows == 5);
    fclose(fixture);
    mv_context_destroy(runner);
    assert(!mv_context_create(0, 5));
    assert(!mv_context_create(-1, 5));
    assert(!mv_context_create(NAN, 5));
    assert(!mv_context_create(INFINITY, 5));
    /* A positive finite rate can still have an infinite reciprocal. */
    assert(!mv_context_create(DBL_MIN / 16, 5));
    MvContext *slow = mv_context_create(DBL_MIN, 5);
    assert(slow);
    mv_context_destroy(slow);
    assert(mv_context_ticks(NULL) == 0);
    assert(mv_context_dropped_seconds(NULL) == 0);
    MvGameInfo input = {"My game", "1.0", "example.game"};
    MvContext *identified = mv_context_create_with_game_dir_and_info(60, 5, ".", &input);
    assert(identified);
    input.name = "changed";
    input.version = NULL;
    MvGameInfo copied = {0};
    assert(mv_game_info(identified, &copied) == MV_OK);
    assert(!strcmp(copied.name, "My game") && !strcmp(copied.version, "1.0"));
    assert(!strcmp(copied.id, "example.game"));
    MvGameInfo other_input = {"Other", NULL, "other.id"};
    MvContext *other = mv_context_create_with_game_info(60, 5, &other_input);
    MvGameInfo other_copy = {0};
    assert(other && mv_game_info(other, &other_copy) == MV_OK);
    assert(!strcmp(other_copy.name, "Other") && !other_copy.version);
    assert(!strcmp(other_copy.id, "other.id"));
    assert(!strcmp(copied.name, "My game") && !strcmp(copied.id, "example.game"));
    MvContext *empty_info = mv_context_create_with_game_info(60, 5, NULL);
    MvGameInfo empty = {"old", "old", "old"};
    assert(empty_info && mv_game_info(empty_info, &empty) == MV_OK);
    assert(!empty.name && !empty.version && !empty.id);
#ifndef _WIN32
    assert(setenv("MALVADO_PROJECT_INFO", "v1;n=47616d6520e29883;v=312e32;i=6578616d706c652e6964", 1) == 0);
    MvContext *managed = mv_context_create(60, 5);
    MvGameInfo managed_info = {0};
    assert(managed && mv_game_info(managed, &managed_info) == MV_OK);
    assert(!strcmp(managed_info.name, "Game ☃"));
    assert(!strcmp(managed_info.version, "1.2"));
    assert(!strcmp(managed_info.id, "example.id"));
    MvContext *explicit_empty = mv_context_create_with_game_info(60, 5, NULL);
    MvGameInfo explicit_info = {0};
    assert(explicit_empty && mv_game_info(explicit_empty, &explicit_info) == MV_OK);
    assert(!explicit_info.name && !explicit_info.version && !explicit_info.id);
    mv_context_destroy(explicit_empty);
    mv_context_destroy(managed);
    assert(setenv("MALVADO_PROJECT_INFO", "v1;i=7061727469616c", 1) == 0);
    managed = mv_context_create(60, 5);
    assert(managed && mv_game_info(managed, &managed_info) == MV_OK);
    assert(!managed_info.name && !managed_info.version && !strcmp(managed_info.id, "partial"));
    mv_context_destroy(managed);
    assert(setenv("MALVADO_PROJECT_INFO", "v1;i=zz", 1) == 0);
    assert(!mv_context_create(60, 5));
    assert(setenv("MALVADO_PROJECT_INFO", "v1;", 1) == 0);
    assert(!mv_context_create(60, 5));
    assert(setenv("MALVADO_PROJECT_INFO", "v1;i=610062", 1) == 0);
    assert(!mv_context_create(60, 5));
    assert(setenv("MALVADO_PROJECT_INFO", "v1;i=80", 1) == 0);
    assert(!mv_context_create(60, 5));
    assert(setenv("MALVADO_PROJECT_INFO", "v1;i=c285", 1) == 0);
    assert(!mv_context_create(60, 5));
    assert(unsetenv("MALVADO_PROJECT_INFO") == 0);
#endif
    assert(mv_game_info(NULL, &empty) == MV_INVALID_ARGUMENT);
    assert(mv_game_info(identified, NULL) == MV_INVALID_ARGUMENT);
    char bad_control[] = {'n', (char)0x80, '\0'};
    MvGameInfo invalid = {bad_control, NULL, NULL};
    assert(!mv_context_create_with_game_info(60, 5, &invalid));
    char field_limit[MALVADO_GAME_INFO_FIELD_MAX + 1];
    memset(field_limit, 'x', MALVADO_GAME_INFO_FIELD_MAX);
    field_limit[MALVADO_GAME_INFO_FIELD_MAX] = '\0';
    invalid = (MvGameInfo){field_limit, NULL, NULL};
    MvContext *field_limit_context = mv_context_create_with_game_info(60, 5, &invalid);
    assert(field_limit_context);
    mv_context_destroy(field_limit_context);
    assert(malvado_game_info_text_valid(field_limit, MALVADO_GAME_INFO_FIELD_MAX));
    assert(!malvado_game_info_text_valid(field_limit, MALVADO_GAME_INFO_FIELD_MAX + 1));
    static const char valid_unicode[] = "\xf0\x9f\x9a\x80";
    static const char invalid_unicode_control[] = "\xc2\x85";
    assert(malvado_game_info_text_valid(valid_unicode, sizeof(valid_unicode) - 1));
    assert(!malvado_game_info_text_valid(invalid_unicode_control, sizeof(invalid_unicode_control) - 1));
    char packet[MALVADO_GAME_INFO_FIELD_MAX * 2 + 7];
    memcpy(packet, "v1;n=", 5);
    for (size_t i = 0; i < MALVADO_GAME_INFO_FIELD_MAX; ++i) {
        packet[5 + i * 2] = '6';
        packet[6 + i * 2] = '1';
    }
    size_t packet_length = 5 + MALVADO_GAME_INFO_FIELD_MAX * 2;
    MalvadoDecodedGameInfo decoded;
    char decoded_storage[MALVADO_GAME_INFO_FIELD_MAX + 1];
    assert(malvado_game_info_packet_decode(packet, packet_length, &decoded,
                                           decoded_storage, sizeof(decoded_storage)));
    static const char control_packet[] = "v1;n=c285";
    assert(!malvado_game_info_packet_decode(control_packet, sizeof(control_packet) - 1,
                                            &decoded, decoded_storage, sizeof(decoded_storage)));
    packet[packet_length++] = '6';
    packet[packet_length++] = '1';
    assert(!malvado_game_info_packet_decode(packet, packet_length, &decoded,
                                            decoded_storage, sizeof(decoded_storage)));
    char control[] = {'n', '\x7f', '\0'};
    invalid = (MvGameInfo){control, NULL, NULL};
    assert(!mv_context_create_with_game_info(60, 5, &invalid));
    invalid = (MvGameInfo){"", NULL, NULL};
    assert(!mv_context_create_with_game_info(60, 5, &invalid));
    char too_long[4098];
    memset(too_long, 'x', sizeof(too_long) - 1);
    too_long[sizeof(too_long) - 1] = '\0';
    invalid = (MvGameInfo){too_long, NULL, NULL};
    assert(!mv_context_create_with_game_info(60, 5, &invalid));
    mv_context_destroy(empty_info);
    mv_context_destroy(other);
    mv_context_destroy(identified);
    assert(!mv_context_create(60, 0));
    MvContext *a = mv_context_create(10, 5);
    MvContext *b = mv_context_create(20, 5);
    assert(a && b);
    unsigned steps = 99;
    assert(mv_context_advance(a, 0.25, &steps) == MV_OK && steps == 2);
    assert(mv_context_ticks(a) == 2 && mv_context_ticks(b) == 0);
    assert(mv_context_advance(b, 0.1, &steps) == MV_OK && steps == 2);
    unsigned unchanged = steps;
    double dropped_before = mv_context_dropped_seconds(a);
    assert(mv_context_advance(NULL, 1, &steps) == MV_INVALID_ARGUMENT && steps == unchanged);
    assert(mv_context_advance(a, -1, &steps) == MV_INVALID_ARGUMENT && steps == unchanged);
    assert(mv_context_advance(a, NAN, &steps) == MV_INVALID_ARGUMENT && steps == unchanged);
    assert(mv_context_advance(a, INFINITY, &steps) == MV_INVALID_ARGUMENT && steps == unchanged);
    assert(mv_context_advance(a, 1, NULL) == MV_INVALID_ARGUMENT);
    assert(mv_context_ticks(a) == 2 && mv_context_dropped_seconds(a) == dropped_before);
    assert(mv_context_advance(a, 0, &steps) == MV_OK && steps == 0);
    assert(mv_context_ticks(a) == 2 && mv_context_dropped_seconds(a) == dropped_before);
    assert(mv_context_advance(a, 1.03, &steps) == MV_OK && steps == 5);
    assert(mv_context_dropped_seconds(a) > 0.4);
    MvContext *overflow = mv_context_create(10, 5);
    assert(overflow);
    assert(mv_context_advance(overflow, DBL_MAX, &steps) == MV_OK);
    uint64_t before = mv_context_ticks(overflow);
    unsigned previous_steps = steps;
    double previous_dropped = mv_context_dropped_seconds(overflow);
    assert(mv_context_advance(overflow, DBL_MAX, &steps) == MV_OVERFLOW);
    assert(mv_context_ticks(overflow) == before && steps == previous_steps);
    assert(mv_context_dropped_seconds(overflow) == previous_dropped);
    mv_context_destroy(overflow);
    /* A tick is too small to change DBL_MAX. Even a large step limit must
     * finish promptly and preserve the public clock accounting. */
    MvContext *large = mv_context_create(60, UINT_MAX);
    assert(large);
    assert(mv_context_advance(large, DBL_MAX, &steps) == MV_OK);
    assert(steps == UINT_MAX && mv_context_ticks(large) == UINT_MAX);
    assert(isfinite(mv_context_dropped_seconds(large)) &&
           mv_context_dropped_seconds(large) > 0);
    double large_dropped = mv_context_dropped_seconds(large);
    steps = 123;
    assert(mv_context_advance(large, DBL_MAX, &steps) == MV_OVERFLOW);
    assert(steps == 123 && mv_context_ticks(large) == UINT_MAX);
    assert(mv_context_dropped_seconds(large) == large_dropped);
    mv_context_destroy(large);
    mv_context_destroy(a);
    mv_context_destroy(b);
    mv_context_destroy(NULL);
    return 0;
}
