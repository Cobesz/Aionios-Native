// SPDX-License-Identifier: GPL-3.0-or-later
// Headless ImGui. The optional pipe test needs synthetic logs and an isolated helper environment.
#include "test_framework.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "play/play_report.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

NXTEST_GROUP(play_report)

namespace {
struct Screen {
    Screen() {
        ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {1280, 800};
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        unsigned char* pixels;
        int w, h;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    }
    ~Screen() { nxrt::play::leave_report(); ImGui::DestroyContext(); }

    std::string frame(const char* activate = nullptr) {
        auto& ctx = *ImGui::GetCurrentContext();
        if (activate) {
            for (auto* win : ctx.Windows)
                if (std::strstr(win->Name, "##private_report") && !std::strstr(win->Name, "##preview"))
                    ImGui::ActivateItemByID(win->GetID(activate));
        }
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({940, 600});
        ImGui::Begin("Settings");
        ImGui::LogToBuffer();
        nxrt::play::draw_report(false, ctx.FrameCount == 1);
        std::string text(ctx.LogBuffer.c_str());
        ImGui::LogFinish();
        ImGui::End();
        ImGui::Render();
        return text;
    }
};
}

NXTEST(report_form) {
    Screen screen;
    screen.frame();
    const auto text = screen.frame();
    CHECK(text.find("Previous launch log") != std::string::npos);
    CHECK(text.find("Current launch log") != std::string::npos);
    CHECK(text.find("Review report") != std::string::npos);
    CHECK(text.find("Send report") == std::string::npos);
}

NXTEST(report_review_requires_consent) {
    if (!std::getenv("AIONIOS_TEST_REPORT_FIXTURE")) {
        nxtest::skip("requires synthetic report fixture");
        return;
    }
    Screen screen;
    screen.frame();
    screen.frame("Review report");  // No log is selected by default.
    CHECK(screen.frame().find("Review report") != std::string::npos);
    screen.frame("Previous launch log");
    screen.frame("Current launch log");
    screen.frame("Review report");
    std::string text;
    for (int i = 0; i < 500; ++i) {
        text = screen.frame();
        if (text.find("Preparing preview") == std::string::npos) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(text.find("TEST PREVIOUS") != std::string::npos);
    CHECK(text.find("TEST CURRENT") != std::string::npos);
    CHECK(text.find("Send report") != std::string::npos);
    CHECK(screen.frame("Send report").find("Back to edit") != std::string::npos);
    screen.frame("Back to edit");
    CHECK(screen.frame().find("Review report") != std::string::npos);
}
