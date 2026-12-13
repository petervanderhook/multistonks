#pragma once
#include "native-world-witness.hpp"

namespace stonks::saveevidence {
// Value-only transfer of one historical, locally observed native generation.
// No native pointers, handles, spans, RValues, callbacks or full HOP1 payload.
// Construction grants no authority: only NativeSaveEvidence's gated engine-
// thread getter supplies the actual accepted Arm/Bind/proof observations.
struct WorldObservation {
    hostopening::Key openingReceiptId{};
    hostopening::Digest openingFingerprint{};
    worldwitness::Submission submission;
    worldwitness::CommitIndex commit;
    worldwitness::Result result;
};
// Before local persistence, the caller must look up the immutable HOP1 record
// by submission.context.world, verify these exact receipt/fingerprint bytes and
// provenance, then pass the actual record and observation to the manifest store.
// This DTO never grants native reload, actor completeness, checkpoint or Ready.
}
