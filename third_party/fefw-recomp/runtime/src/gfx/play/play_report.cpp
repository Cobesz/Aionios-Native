// SPDX-License-Identifier: GPL-3.0-or-later
// A single private pipe pair carries one preview and its confirmation. No shell, temp files
// or persistent upload permission. Only the setup helper can send the frozen snapshot.
#include "play_report.h"
#include <SDL3/SDL.h>
#include <atomic>
#include <cstring>
#include <string>
#include "imgui.h"
#include "nxrt/log.h"

namespace nxrt::play {
namespace {
std::atomic<bool> typing{false};
enum class Stage { Edit, Preparing, Review, Sending, Done, Failed };
struct Report {
    SDL_Process* child = nullptr;
    Stage stage = Stage::Edit;
    bool initialized = false, previous = false, current = false, dump = false, screenshot = false, build_info = false, agree = false;
    int category = 0;
    char note[512]{};
    std::string message;
    Uint64 started = 0;

    void close() {
        if (child) SDL_DestroyProcess(child);  // EOF cancels an unconfirmed preview
        child = nullptr;
    }
    void fail(const char* reason) {
        close();
        stage = Stage::Failed;
        message = reason;
    }
    bool write(const std::string& line) {
        SDL_IOStream* in = SDL_GetProcessInput(child);
        return in && SDL_WriteIO(in, line.data(), line.size()) == line.size();
    }
    void prepare() {
        close();
        agree = false;
        message.clear();
        const char* python = SDL_getenv("AIONIOS_REPORT_PYTHON");
        const char* script = SDL_getenv("AIONIOS_REPORT_HELPER");
        if (!python || !script) return fail("helper");
        const char* args[] = {python, "-I", "-B", script, nullptr};
        log_flush();
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
        child = SDL_CreateProcessWithProperties(props);
        SDL_DestroyProperties(props);
        const int flags = (previous ? 1 : 0) | (current ? 2 : 0) | (current && dump ? 4 : 0) |
                          (current && screenshot ? 8 : 0) | (build_info ? 16 : 0);
        std::string text(note);
        for (char& c : text) if (c == '\r' || c == '\n') c = ' ';
        if (!child || !write(std::to_string(flags) + " " + std::to_string(category) + " " + text + "\n"))
            return fail("helper");
        started = SDL_GetTicks();
        stage = Stage::Preparing;
    }
    void poll() {
        if (stage != Stage::Preparing && stage != Stage::Sending) return;
        auto* out = SDL_GetProcessOutput(child);
        if (!out) return fail("helper");
        // Nonblocking streams. Limit work per frame even for multi-megabyte logs.
        for (int i = 0; i < 32; ++i) {
            char chunk[16384];
            const size_t n = SDL_ReadIO(out, chunk, sizeof chunk);
            if (!n) {
                if (SDL_GetIOStatus(out) == SDL_IO_STATUS_EOF || SDL_GetTicks() - started > (stage == Stage::Sending ? 240000u : 90000u))
                    fail("timeout");
                return;
            }
            message.append(chunk, n);
            if (message.size() > 5 * 1024 * 1024 + 16) return fail("size");
            if (message.back() != '\0') continue;
            message.pop_back();
            if (stage == Stage::Preparing && message.rfind("review ", 0) == 0) {
                message.erase(0, 7);
                stage = Stage::Review;
            } else {
                close();
                if (stage == Stage::Sending && message.rfind("sent ", 0) == 0 && message.size() == 37) {
                    message.erase(0, 5);
                    stage = Stage::Done;
                } else {
                    if (message.rfind("error ", 0) == 0) message.erase(0, 6);
                    stage = Stage::Failed;
                }
            }
            return;
        }
    }
};
Report report;
}  // namespace

bool report_typing() { return typing.load(std::memory_order_relaxed); }

void leave_report() {
    typing = false;
    if (report.stage == Stage::Sending || report.stage == Stage::Done) return;
    report.close();
    report = {};
}

void draw_report(bool zh, bool entering) {
    auto t = [zh](const char* cn, const char* en) { return zh ? cn : en; };
    Report& r = report;
    const char* prev = SDL_getenv("AIONIOS_LOG_PREV");
    const bool has_prev = prev && *prev;
    if (!r.initialized) {
        r.initialized = true;
        entering = true;
    }
    r.poll();
    typing = false;
    ImGui::BeginChild("##private_report", ImVec2(0, 0));
    ImGui::TextColored(ImVec4(0.94f, 0.81f, 0.48f, 1), "%s", t("报告问题", "Report a bug"));
    ImGui::TextWrapped("%s", t("自愿提交。仅点击发送才会上传至 puddz.org 的项目维护者私人收件箱，七天后过期。",
        "Reporting is optional. Only the final send button uploads to the maintainer's private inbox at puddz.org. Reports expire after 7 days."));
    ImGui::Separator();
    if (r.stage == Stage::Edit) {
        const char* choices[] = {t("一般问题","Game issue"), t("上次启动崩溃","Crash on previous launch"),
            t("Steam 键或叠加层崩溃","Steam button / overlay crash"), t("画面","Graphics"),
            t("声音","Sound"), t("控制","Controls"), t("性能","Performance")};
        if (entering) ImGui::SetKeyboardFocusHere();
        ImGui::Combo(t("问题类型","Problem"), &r.category, choices, IM_ARRAYSIZE(choices));
        ImGui::InputTextWithHint("##note", t("补充说明（可选）","What happened? (optional)"), r.note, sizeof r.note);
        typing = ImGui::IsItemActive();
        ImGui::TextWrapped("%s", t("选择至少一份日志。日志可能含版本、显卡、驱动、设置、模组名称、游戏事件和错误。不会发送存档或内存转储。",
            "Choose at least one log. Logs may include build, GPU, driver, settings, mod names, game events and errors. No save files or memory dumps."));
        ImGui::BeginDisabled(!has_prev);
        ImGui::Checkbox(t("上次启动日志","Previous launch log"), &r.previous);
        ImGui::SameLine();
        ImGui::TextDisabled("%s", has_prev ? prev : t("无","Unavailable"));
        ImGui::EndDisabled();
        ImGui::Checkbox(t("本次启动日志","Current launch log"), &r.current);
        if (const char* now = SDL_getenv("AIONIOS_LOG_NOW")) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", now);
        }
        if (!r.current) r.dump = r.screenshot = false;
        ImGui::BeginDisabled(!r.current);
        ImGui::Checkbox(t("本次最近的 F8 线程信息","Latest F8 thread details from this launch"), &r.dump);
        ImGui::Checkbox(t("允许附上本次最近的 F8 截图","Allow the latest F8 screenshot from this launch"), &r.screenshot);
        ImGui::EndDisabled();
        ImGui::Checkbox(t("附上版本、平台和程序文件指纹","Include version, platform and build fingerprint"), &r.build_info);
        if (r.build_info)
            ImGui::TextWrapped("%s", t("指纹只来自报告工具、安装脚本和运行库。","The fingerprint covers only the report helper, setup script and runtime library."));
        ImGui::Spacing();
        ImGui::TextWrapped("%s", t("预览会列出问题类型、说明和选中的数据。较长的日志会省略中间部分。随时关闭即可取消。",
            "Review your category, note and selected data before sending. Long logs omit the middle. Close the menu to cancel."));
        ImGui::BeginDisabled(!r.current && !r.previous);
        if (ImGui::Button(t("预览报告","Review report"))) r.prepare();
        ImGui::EndDisabled();
    } else if (r.stage == Stage::Review) {
        ImGui::TextWrapped("%s", t("私人收件箱会扫描问题类型、说明和所选数据。请检查个人信息。IP 用于限流。关闭或返回不会发送。",
            "The private inbox scans your category, optional note and selected data for malware. Check for personal details. Your IP is used for rate limits. Back or close cancels."));
        if (r.screenshot) ImGui::TextWrapped("%s", t("将发送原始 F8 截图，可能含个人信息。服务器仅保留图像像素。", "Sends the unredacted F8 screenshot. Personal details may be visible. The server keeps only the image pixels."));
        ImGui::BeginChild("##preview", ImVec2(0, -3.8f * ImGui::GetFrameHeightWithSpacing()), true,
                          ImGuiWindowFlags_HorizontalScrollbar);
        ImGui::TextUnformatted(r.message.data(), r.message.data() + r.message.size());
        ImGui::EndChild();
        ImGui::Checkbox(t("我同意发送以上所选内容","I agree to send the selected information"), &r.agree);
        if (ImGui::Button(t("返回修改","Back to edit"))) {
            r.close();
            r.stage = Stage::Edit;
            r.message.clear();
            r.agree = false;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!r.agree);
        if (ImGui::Button(t("发送报告","Send report"))) {
            r.message.clear();
            r.stage = Stage::Sending;
            r.started = SDL_GetTicks();
            if (!r.write("SEND\n")) r.fail("unavailable");
        }
        ImGui::EndDisabled();
    } else if (r.stage == Stage::Done) {
        ImGui::TextUnformatted(t("发送成功。报告编号：","Sent. Your report ID is"));
        ImGui::TextUnformatted(r.message.c_str());
        if (ImGui::Button(t("完成","Done"))) r = {};
    } else if (r.stage == Stage::Failed) {
        const char* why = t("无法确认提交结果。请检查网络或稍后重试。","No receipt. Check your connection or try again later.");
        if (r.message == "size" || r.message == "413" || r.message == "image")
            why = t("文件过大或截图无效。请减少附件。","Report too large or screenshot invalid. Try fewer attachments.");
        if (r.message == "mark" || r.message == "empty" || r.message == "missing" || r.message == "prepare")
            why = t("找不到所选日志或 F8 标记。请更改选择。","A log or F8 mark is unavailable. Change the selection and try again.");
        if (r.message == "helper") why = t("请使用启动器启动游戏。","Reporting requires a current launcher package.");
        if (r.message == "422") why = t("报告未通过检查。请检查内容或移除附件。","Report rejected. Check the text or remove attachments.");
        if (r.message == "503") why = t("收件箱或安全检查暂不可用。请稍后再试。","Inbox or security checks unavailable. Try again later.");
        if (r.message == "429") why = t("已达到提交上限。请稍后再试。","Submission limit reached. Try again in an hour.");
        ImGui::TextWrapped("%s", why);
        if (ImGui::Button(t("返回修改","Back to edit"))) r.stage = Stage::Edit;
    } else {
        ImGui::TextUnformatted(r.stage == Stage::Preparing ? t("正在准备预览...","Preparing preview...")
                                                            : t("正在发送...","Sending..."));
    }
    ImGui::EndChild();
}
}  // namespace nxrt::play
