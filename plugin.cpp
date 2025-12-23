using namespace RE;
using namespace SKSE;

std::unordered_map<FormID, std::string> data;
const std::filesystem::path basePath{"Data/AutoExec/Quests/"};
RE::BSScript::Internal::VirtualMachine* vm;
RE::BSScript::IObjectHandlePolicy* policy;
TESQuest* autoExecQuest;

void RunBatchFile(std::string fileName) {
    RE::VMHandle handle = policy->GetHandleForObject(autoExecQuest->GetFormType(), autoExecQuest);
    if (handle == policy->EmptyHandle()) return;

    RE::BSFixedString scriptName = "AutoExec_Script";
    RE::BSFixedString functionName = "ParseFile";

    RE::BSTSmartPointer<RE::BSScript::Object> papyrusObject;
    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> resultCallback;

    if (!vm->FindBoundObject(handle, scriptName.c_str(), papyrusObject)) {
        return;
    }

    // prepare arguments (here: one string)
    auto args = RE::MakeFunctionArguments(std::move(fileName));

    vm->DispatchMethodCall1(papyrusObject, functionName, args, resultCallback);
}

class MySink : public BSTEventSink<TESQuestStageEvent> {
    BSEventNotifyControl ProcessEvent(const TESQuestStageEvent* event,
                                      BSTEventSource<TESQuestStageEvent>* source) override {
        if (event->formID) {
            auto lookup = data.find(event->formID);
            if (lookup != data.end()) {
                std::filesystem::path stageCommand = basePath / lookup->second / (std::to_string(event->stage) + ".txt");
                if (std::filesystem::exists(stageCommand)) {
                    RunBatchFile(stageCommand.string());
                }
            }
        }
        return BSEventNotifyControl::kContinue;
    }
};

void FindQuestBatFiles() {
    if (!std::filesystem::exists(basePath)) return;
    for (auto& dir : std::filesystem::directory_iterator(basePath)) {
        if (!dir.is_directory()) continue;
        std::string editorID = dir.path().filename().string();
        TESQuest* quest = TESForm::LookupByEditorID<TESQuest>(editorID);
        if (quest) {
            data[quest->GetFormID()] = editorID;
        }
    }
}

void Setup() {
    FindQuestBatFiles();
    if (!data.empty()) {
        vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) return; // overcautios I think?
        policy = vm->GetObjectHandlePolicy();
        if (!policy) return;
        autoExecQuest = TESForm::LookupByEditorID<TESQuest>("AutoExec");
        if (!autoExecQuest) return;

        static MySink theSink;
        ScriptEventSourceHolder::GetSingleton()->AddEventSink(&theSink);
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    SKSE::Init(skse);

    SKSE::GetMessagingInterface()->RegisterListener([](SKSE::MessagingInterface::Message* message) {
        if (message->type == SKSE::MessagingInterface::kDataLoaded) {
            Setup();
        };
    });

    return true;
}