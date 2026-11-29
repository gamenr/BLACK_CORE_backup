#pragma once
#include "util.hpp"

namespace bc {
// Public API of the transactional tweak engine. All commands take allowlisted tweak IDs only.
Json Tweaks_List();                                   // catalog + live state of every tweak
Json Tweaks_Preview(const std::string& id, std::string& err);   // dry-run: current -> target per operation
Json Tweaks_Apply(const std::string& id, std::string& err);     // snapshot -> apply -> verify (auto-rollback on failure)
Json Tweaks_Revert(const std::string& id, std::string& err);    // restore the latest applied transaction
Json Tweaks_RevertAll();
Json Tweaks_History();
Json Profiles_List();                                 // gaming profiles = bundles of catalog tweaks
Json Profiles_Apply(const std::string& profile, std::string& err);
Json Profiles_Revert(const std::string& profile, std::string& err);
Json Backup_Export(std::string& err);                 // writes %LOCALAPPDATA%\\BLACK_CORE\\exports\\backup-*.json
Json Backup_List();
Json Backup_Import(const std::string& file, std::string& err);   // validated, never imports "pending"
Json Tweaks_RecoveryStatus();                         // pending (unrecovered) transactions, for the UI banner
Json Tweaks_Recover();                                // retry recovery now: verified restore of every pending transaction
void Tweaks_RecoverPending();                         // call at startup: roll back half-finished transactions
} // namespace bc
