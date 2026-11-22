#include "PCH.h"
#include <ShlObj.h>
#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <string>

namespace
{
    // Every HUD message line (Debug.Notification, item added, a mod's "installed" line, the radio's "signal found")
    // reaches the HUD as a ShowHUDMessageEvent sent through BSTEventSource<ShowHUDMessageEvent>::Notify. Fallout4VR.exe
    // 1.2.72.0 sends that event from exactly three places, all into the Notify at kNotify: SendHUDMessage::ShowHUDMessage
    // (CALL at kShowSite), its radio-icon variant used for "%s signal found." (CALL at kRadioSite) and a third sender
    // that tail-calls it (JMP at kTailSite). Each is redirected to filteredNotify, which drops the messages whose text
    // contains one of kHidden and passes the rest on unchanged. RVAs and bytes from ghidra_fo4vr and the unpacked exe.
    constexpr std::uintptr_t kNotify = 0xAFEDC0;
    constexpr std::array<std::uint8_t, 12> kNotifyBytes{ 0x48, 0x89, 0x54, 0x24, 0x10, 0x57, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x78 };
    constexpr std::uintptr_t kShowSite = 0xAFBE88;   // E8 rel32
    constexpr std::uintptr_t kRadioSite = 0xAFD057;  // E8 rel32
    constexpr std::uintptr_t kTailSite = 0xAFDCBF;   // E9 rel32

    // ShowHUDMessageEvent as SendHUDMessage builds it (FUN_140a318b0): message and sound strings, then three flags.
    struct ShowHUDMessageEvent
    {
        RE::BSFixedString message;  // 00
        RE::BSFixedString sound;    // 08
    };

    // Lower-case fragments; a message containing one is not shown. Script and mod chatter only: quest, location and
    // level-up notices use other events and are never seen here.
    constexpr std::array<std::string_view, 12> kHidden{
        "signal found",                                     // radio stations, at every new game and travel
        "installed",                                        // "<mod> installed", "installed successfully"
        "initialized", "initialised",                       // "<mod> MCM control quest initialized"
        "leveled list", "levelled list", "level list",      // "added to leveled lists"
        "launched",
        "holotape",                                         // settings holotapes handed out at start
        "settings",
        "mcm",
        "version",                                          // "<mod> version x.y running"
    };

    using Notify = void (*)(void* a_source, const ShowHUDMessageEvent* a_event);
    Notify s_notify{ nullptr };

    std::uintptr_t live(std::uintptr_t a_rva) { return REL::Module::get().base() + a_rva; }

    bool hidden(std::string_view a_text)
    {
        std::string lower(a_text);
        std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return std::ranges::any_of(kHidden, [&](std::string_view fragment) { return lower.find(fragment) != std::string::npos; });
    }

    // Runs on whichever thread sends the message (the game thread, or a Papyrus VM thread for Debug.Notification);
    // it reads only the constant table above and logs through spdlog's thread-safe sink.
    void filteredNotify(void* a_source, const ShowHUDMessageEvent* a_event) noexcept
    {
        try {
            const std::string_view text = a_event ? std::string_view(a_event->message.c_str()) : std::string_view{};
            if (!text.empty() && hidden(text)) {
                spdlog::info("hidden: {}", text);
                return;
            }
            spdlog::info("shown: {}", text);
        } catch (...) {
            // a failed check or log line never costs the player a message
        }
        s_notify(a_source, a_event);
    }

    bool siteTargets(std::uintptr_t a_site, std::uint8_t a_opcode, std::uintptr_t a_target)
    {
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(a_site);
        std::int32_t displacement{};
        std::memcpy(&displacement, bytes + 1, sizeof(displacement));
        return bytes[0] == a_opcode && a_site + 5 + displacement == a_target;
    }

    bool installFilter()
    {
        const auto notify = live(kNotify);
        if (std::memcmp(reinterpret_cast<const void*>(notify), kNotifyBytes.data(), kNotifyBytes.size()) != 0) {
            spdlog::error("ShowHUDMessageEvent Notify at {:X} differs; filter not installed", kNotify);
            return false;
        }
        if (!siteTargets(live(kShowSite), 0xE8, notify) || !siteTargets(live(kRadioSite), 0xE8, notify) ||
            !siteTargets(live(kTailSite), 0xE9, notify)) {
            spdlog::error("a ShowHUDMessageEvent call site differs; filter not installed");
            return false;
        }
        s_notify = reinterpret_cast<Notify>(notify);
        auto& trampoline = F4SE::GetTrampoline();
        trampoline.write_call<5>(live(kShowSite), &filteredNotify);
        trampoline.write_call<5>(live(kRadioSite), &filteredNotify);
        trampoline.write_branch<5>(live(kTailSite), &filteredNotify);
        spdlog::info("filter installed ({} hidden fragments)", kHidden.size());
        return true;
    }

    void initializeLog()
    {
        wchar_t documents[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, SHGFP_TYPE_CURRENT, documents))) {
            throw std::runtime_error("Documents folder is unavailable");
        }
        const auto directory = std::filesystem::path(documents) / L"My Games" / L"Fallout4VR" / L"F4SE";
        std::filesystem::create_directories(directory);
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((directory / L"HUDMessageFilter.log").string(), true);
        auto logger = std::make_shared<spdlog::logger>("HUDMessageFilter", std::move(sink));
        logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
        logger->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(logger));
    }
}

// Query rejects the editor and anything but Fallout4VR.exe 1.2.72.0 (the module version, never
// QueryInterface::RuntimeVersion(), which reports F4SEVR's flat-compatibility value).
extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Query(
    const F4SE::QueryInterface* query, F4SE::PluginInfo* info) noexcept
{
    try {
        if (!query || !info) {
            return false;
        }
        initializeLog();
        info->infoVersion = F4SE::PluginInfo::kVersion;
        info->name = "HUDMessageFilter";
        info->version = 1;
        if (query->IsEditor() || !REL::Module::IsVR() ||
            REL::Module::get().version() != F4SE::RUNTIME_VR_1_2_72) {
            spdlog::error("Fallout4VR.exe 1.2.72.0 is required");
            return false;
        }
        spdlog::info("Query complete");
        return true;
    } catch (...) {
        return false;
    }
}

extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* load) noexcept
{
    try {
        if (!load) {
            return false;
        }
        F4SE::Init(load, false);
        F4SE::AllocTrampoline(64);
        if (!installFilter()) {
            return false;
        }
        spdlog::info("Load complete");
        return true;
    } catch (...) {
        return false;
    }
}
