#pragma once

// Steps the DM between its current shape and a defocus-like shape and records, for a range of
// delays after the step, how much of the spot movement is still missing (1 = not moved, 0 = settled).
// Writes measurements\dm_settling_<date>.csv and returns a short summary in summary.
// Runs in the AO thread: uses camera snapshots and the DM, the AO loop must not be running.
bool MeasureDMSettling(CString &summary);
