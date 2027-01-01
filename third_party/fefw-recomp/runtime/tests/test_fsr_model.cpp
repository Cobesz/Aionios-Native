// SPDX-License-Identifier: GPL-3.0-or-later
// [dlss] fsr_model: Auto / FSR 4 full / FSR 4 Lite / FSR 3.1, and the Linux provider network override.
#include "../src/gfx/extras/temporal.h"
#include "nxrt/config.h"
#include "test_framework.h"

NXTEST_GROUP(fsr_model)

NXTEST(fsr_model_words_and_provider_env) {
    using namespace nxrt::extras;
    CHECK_EQ(fsr_model_canonical(""), std::string("auto"));
    CHECK_EQ(fsr_model_canonical("auto"), std::string("auto"));
    CHECK_EQ(fsr_model_canonical("FSR4"), std::string("fsr4"));
    CHECK_EQ(fsr_model_canonical("full"), std::string("fsr4"));
    CHECK_EQ(fsr_model_canonical("fsr4-lite"), std::string("fsr4_lite"));
    CHECK_EQ(fsr_model_canonical("lite"), std::string("fsr4_lite"));
    CHECK_EQ(fsr_model_canonical("FSR 3.1"), std::string("fsr3"));
    CHECK_EQ(fsr_model_canonical("3.1"), std::string("fsr3"));
    CHECK_EQ(fsr_model_canonical("bogus"), std::string("auto"));

    CHECK_EQ(fsr_model_request_version("auto"), std::string("4"));
    CHECK_EQ(fsr_model_request_version("fsr4"), std::string("4"));
    CHECK_EQ(fsr_model_request_version("fsr4_lite"), std::string("4"));
    CHECK_EQ(fsr_model_request_version("fsr3"), std::string("3.1"));

    CHECK(fsr_model_provider_env("auto") == nullptr);
    CHECK_EQ(std::string(fsr_model_provider_env("fsr4") ? fsr_model_provider_env("fsr4") : "<null>"), std::string(""));
    CHECK_EQ(std::string(fsr_model_provider_env("fsr4_lite") ? fsr_model_provider_env("fsr4_lite") : "<null>"), std::string("lite"));
    CHECK_EQ(std::string(fsr_model_provider_env("fsr3") ? fsr_model_provider_env("fsr3") : "<null>"), std::string(""));
}

NXTEST(fsr_model_picks_the_requested_version_and_developer_override_wins) {
    using namespace nxrt::extras;
    nxrt::config_set("dlss", "fsr_model", "auto");
    nxrt::config_set("upscale", "fsr_version", "auto");
    CHECK_EQ(ffx_version_for("fsr"), std::string("4"));
    nxrt::config_set("dlss", "fsr_model", "fsr4");
    CHECK_EQ(ffx_version_for("fsr"), std::string("4"));
    nxrt::config_set("dlss", "fsr_model", "fsr4_lite");
    CHECK_EQ(ffx_version_for("fsr"), std::string("4"));
    nxrt::config_set("dlss", "fsr_model", "fsr3");
    CHECK_EQ(ffx_version_for("fsr"), std::string("3.1"));
    // [upscale] fsr_version is the developer override and still wins.
    nxrt::config_set("upscale", "fsr_version", "4");
    CHECK_EQ(ffx_version_for("fsr"), std::string("4"));
    nxrt::config_set("dlss", "fsr_model", "auto");
    nxrt::config_set("upscale", "fsr_version", "auto");
}
