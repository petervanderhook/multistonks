#pragma once
#include "native-client-character.hpp"
#include "../src/native-session-bridge.hpp"
#include "../gameplay/native-property-catalog.hpp"
#include "../gameplay/native-client-world.hpp"
#include <functional>

namespace stonks::clientproperties {
struct Callbacks {
 std::filesystem::path journalRoot;
 std::function<std::optional<clientcharacter::LocalCharacter>()> character;
 // Engine-observed local controller; SDK room lookup omits inactive owners.
 std::function<YYTK::CInstance*(std::int64_t)> controller;
 std::function<std::optional<clientworld::Snapshot>()> world;
 std::function<bool()> quiet;
 // Trusted native rejoin owner, after exact checkpoint load/readbacks.
 std::function<bool(const clientcharacter::LocalCharacter&)> verifiedRestore;
 // Original native save and actual armed generation, never wire paths/IDs.
 std::function<std::optional<custody::Key>(const clientcharacter::LocalCharacter&)> beginCheckpoint;
 std::function<bool(const clientcharacter::LocalCharacter&,const custody::Key&)> checkpointCommitted;
 std::function<void(const std::string&)> log;
};
class NativeClientProperties {
public:
 NativeClientProperties(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,game::NativeSessionBridge&,Callbacks);
 ~NativeClientProperties();
 void Tick(DWORD)noexcept;
 bool Quiescent()const noexcept;
 enum class Disconnect { Waiting, Ready, Checkout, Reload };
 Disconnect DrainDisconnectedRequests(const game::JoinBootstrap& owner)noexcept;
 bool ContinueCheckout(DWORD)noexcept;
 bool CheckpointSafe()const noexcept;
 bool FacilitiesReady(const custody::Key& world,double day)const noexcept;
 bool CanShutdown()const noexcept;
 static YYTK::RValue& Buy(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**);
 static YYTK::RValue& Delete(YYTK::CInstance*,YYTK::CInstance*,YYTK::RValue&,int,YYTK::RValue**);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
