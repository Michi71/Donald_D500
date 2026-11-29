// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <la/structure.h>

using la::PartialType;

TEST_CASE("structure table follows the Owner's Manual topology", "[structure]") {
    // {p1 is PCM, p2 is PCM, ring} for structures 1..7
    constexpr bool expected[7][3] = {
        {false, false, false}, {false, false, true}, {true, false, false}, {true, false, true},
        {false, true, true},   {true, true, false},  {true, true, true},
    };
    for (int n = 1; n <= la::kNumStructures; ++n) {
        const auto& s = la::structure(n);
        INFO("structure " << n);
        CHECK((s.p1 == PartialType::kPcm) == expected[n - 1][0]);
        CHECK((s.p2 == PartialType::kPcm) == expected[n - 1][1]);
        CHECK(s.ring == expected[n - 1][2]);
    }
}

TEST_CASE("out-of-range structure numbers fall back to 1", "[structure]") {
    CHECK(&la::structure(0) == &la::kStructures[0]);
    CHECK(&la::structure(8) == &la::kStructures[0]);
    CHECK(&la::structure(-3) == &la::kStructures[0]);
}

TEST_CASE("combine: ring mix 0 is a plain sum, 1 hides P2", "[structure]") {
    using Catch::Approx;
    CHECK(la::combine(0.5f, 0.25f, 0.0f) == Approx(0.75f));
    // Classic ring: P1 + P1*P2, P2 never on its own.
    CHECK(la::combine(0.5f, 0.25f, 1.0f) == Approx(0.5f + 0.125f));
    CHECK(la::combine(0.0f, 0.8f, 1.0f) == Approx(0.0f));
    // Halfway is the average of both.
    CHECK(la::combine(0.5f, 0.25f, 0.5f) == Approx(0.5f + 0.125f + 0.0625f));
    // Clamping.
    CHECK(la::combine(0.5f, 0.25f, 2.0f) == Approx(la::combine(0.5f, 0.25f, 1.0f)));
    CHECK(la::combine(0.5f, 0.25f, -1.0f) == Approx(la::combine(0.5f, 0.25f, 0.0f)));
}

TEST_CASE("classic ring mix matches the structure's ring flag", "[structure]") {
    for (const auto& s : la::kStructures)
        CHECK(la::classic_ring_mix(s) == (s.ring ? 1.0f : 0.0f));
}
