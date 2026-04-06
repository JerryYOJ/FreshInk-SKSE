#include <spdlog/sinks/basic_file_sink.h>

void InitializeLog() {
    auto logsFolder = SKSE::log::log_directory();
    if (!logsFolder) SKSE::stl::report_and_fail("SKSE log_directory not provided, logs disabled.");
    auto pluginName = SKSE::PluginDeclaration::GetSingleton()->GetName();
    auto logFilePath = *logsFolder / std::format("{}.log", pluginName);
    auto fileLoggerPtr = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logFilePath.string(), true);
    auto loggerPtr = std::make_shared<spdlog::logger>("log", std::move(fileLoggerPtr));
    spdlog::set_default_logger(std::move(loggerPtr));
    spdlog::set_level(spdlog::level::debug);
    spdlog::flush_on(spdlog::level::trace);
}

class RegisterItemAdd : public RE::BSTEventSink<RE::TESContainerChangedEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* event,
        RE::BSTEventSource<RE::TESContainerChangedEvent>*) override {
        
        std::erase_if(letterAgeMap, [](const auto& kv) {
            return (RE::Calendar::GetSingleton()->GetCurrentGameTime() - kv.second) >= 1.0f;
            });
        
        if (!event || event->newContainer != RE::PlayerCharacter::GetSingleton()->GetFormID()) return RE::BSEventNotifyControl::kContinue;
        if (RE::UI::GetSingleton()->IsMenuOpen(RE::MainMenu::MENU_NAME) ||
            RE::UI::GetSingleton()->IsMenuOpen(RE::LoadingMenu::MENU_NAME))
            return RE::BSEventNotifyControl::kContinue;
        RE::TESObjectBOOK* book = RE::TESForm::LookupByID<RE::TESObjectBOOK>(event->baseObj);
        if (!book || book->IsRead()) return RE::BSEventNotifyControl::kContinue;
        
        letterAgeMap[event->baseObj] = RE::Calendar::GetSingleton()->GetCurrentGameTime(); 

        return RE::BSEventNotifyControl::kContinue;
    }

    float GetTimeElapsed(RE::FormID item) {
        if (letterAgeMap.contains(item)) {
            return (RE::Calendar::GetSingleton()->GetCurrentGameTime() - letterAgeMap.at(item)) * 86400.0f; //Get the seconds
        }
        return std::numeric_limits<float>::max();
    }

    std::unordered_map<RE::FormID, float> letterAgeMap;
}g_ItemSink;

SKSEPluginLoad(const SKSE::LoadInterface *skse) {
    SKSE::Init(skse);

    InitializeLog();
    SKSE::AllocTrampoline(1 << 7);

    DIII::ListenForRegistration([](SKSE::MessagingInterface::Message* msg) {
        if (msg->type == DIII::kMessage_GetAPI) {
            auto* api = static_cast<DIII::IAPI*>(msg->data);
            api->RegisterCondition("letterExpireTime", [](const Json::Value& value, RE::FormType type) -> std::unique_ptr<DIII::ICondition> {
                if (type == RE::FormType::Book && value.isUInt()) {
                    class ExpireTimeCondition : public DIII::ICondition {
                    public:
                        ExpireTimeCondition(unsigned int time) : _time(time) {};

                        bool Match(RE::InventoryEntryData* item) const {
                            if (item && item->GetObject() && item->GetObject()->GetFormType() == RE::FormType::Book) {
                                return _time >= g_ItemSink.GetTimeElapsed(item->GetObject()->GetFormID());
                            }
                            return false;
                        }
                    private:
                        unsigned int _time; // In seconds
                    };
                    return std::make_unique<ExpireTimeCondition>(value.asUInt());
                }
                return nullptr;
                });
        }
        });

    RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink(&g_ItemSink);

    return true;
}