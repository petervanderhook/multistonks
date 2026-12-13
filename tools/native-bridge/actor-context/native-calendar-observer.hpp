#pragma once
#include "../title-menu/creation-store.hpp"
#include "../actor-retirement/native-retirement.hpp"
#include <functional>
#include <memory>

namespace stonks::actorcontext::calendar {
// Root normalizes the same durable NativeAssigned creation ticket from actual
// CreatingWorld OR CharacterSelecting state. No SavedHostOpening dependency.
struct Context {
 creation::Key world{},session{},host{};std::uint64_t requestId=0;unsigned slot=0;
 bool operator==(const Context&)const=default;
};
struct Observation {
 Context context;std::uint64_t creationGeneration=0,sequence=0;
 std::int64_t controller=-1;retirement::Number date;
 bool calendarHoliday=false,storm=false,canonicalClosed=false;
 bool factualCalendarOnly=true,wholeActorReady=false,worldAuthority=false;
};
struct Callbacks {
 std::function<bool()> nativeBuildApproved;
 std::function<std::optional<Context>()> currentHostContext;
 // Invoked only after validating the host controller and native day results.
 std::function<void(std::int64_t,const YYTK::RValue&)> applyMarketDay;
 // Root rejects duplicate/foreign ownership before Install; source entry pins
 // independently reject already-modified target bytes.
};
struct Statistics {
 std::uint64_t generations=0,checkCalls=0,holidayCalls=0,stormCalls=0,
   completed=0,rejected=0,aborted=0;const char* stage="disabled";
 bool installed=false,observationAvailable=false;
};
// Default OFF. Process-lifetime cold hooks of check_day_now, get_holiday and
// weather_try_trigger_storm_event. The host can project its market schedule
// through applyMarketDay before settlement. No replay, RNG sampling,
// question/UI mutation or calendar approximation. All originals once and all
// foreign contexts unchanged. Any patch attempt MUST veto module unload.
class NativeCalendarObserver {
public:
 NativeCalendarObserver(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,
                        Callbacks,bool explicitOptIn=false);
 ~NativeCalendarObserver();
 bool BindEngineThread(DWORD)noexcept;
 bool Install()noexcept;
 // Trusted root exact native o_control.Create BEFORE original, AFTER its
 // creation owner enters CreatingWorld. Invalidates old facts on EVERY call.
 // Capture trusted context/generation, attach actual Self identity; no native
 // initialization or original call is made by this notification.
 bool BeforeControllerCreate(YYTK::CInstance* actualSelf)noexcept;
 // Engine thread only. Requires same current normalized ticket, actual sole
 // native controller, unchanged observed creation generation and exact current
 // date. Unavailable/unknown is nullopt, NEVER canonicalClosed=false fallback.
 std::optional<Observation> Read(std::int64_t actualCurrentController)noexcept;
 Statistics Inspect()const noexcept;
 bool CanShutdown()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
