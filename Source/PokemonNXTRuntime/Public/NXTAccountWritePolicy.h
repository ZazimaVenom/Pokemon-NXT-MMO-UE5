#pragma once

// No engine dependency: the same outcome policy is exercised by portable fault
// injection tests. A storage API's return code alone cannot establish rollback.
namespace NXTAccountWritePolicy
{
enum class EOutcome { Committed, NotCommitted, Uncertain };
enum class ESlotState { Present, Absent, Unavailable };

// Save-system errors must never authorize account creation, key replacement or
// abandoning an unverified intent. A known corrupt slot still exists: the
// caller must load/validate it (or recover from its other verified snapshot).
template<class SaveExistsResult>
constexpr ESlotState ClassifyExistence(SaveExistsResult Result)
{
    if (Result == SaveExistsResult::DoesNotExist) return ESlotState::Absent;
    if (Result == SaveExistsResult::OK || Result == SaveExistsResult::Corrupt) return ESlotState::Present;
    return ESlotState::Unavailable;
}

template<class Write, class ReadMatches, class Absent, class Remove>
EOutcome WriteVerified(Write&& WriteSnapshot, ReadMatches&& HasExactSnapshot,
                       Absent&& SnapshotIsDefinitelyAbsent, Remove&& RemoveSnapshot)
{
    WriteSnapshot();
    if (HasExactSnapshot()) return EOutcome::Committed;
    // Removing an unverified target prevents it from winning account generation
    // selection or replaying an abandoned trade intent after restart. Account
    // callers retain the untouched rotating alternate snapshot.
    if (SnapshotIsDefinitelyAbsent() || RemoveSnapshot()) return EOutcome::NotCommitted;
    return EOutcome::Uncertain;
}
}
