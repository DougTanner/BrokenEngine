<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T00:53:40.640Z","dependsOn":[],"tier":3} -->
# Wait for Export Workers Before Destroying Their Jobs

## Context

When a DataPacker run fails at the wrong moment, export jobs can be destroyed
while worker threads still use them. The run has already failed at that point,
so the harm is a possible crash or memory misuse in place of the clean error
report. Published packs are not affected, because the type never reaches its
publish step.

Found by reading the code during a review of `DataPacker/Source`; no run has
shown it. The defect is older than that review, which changed no code.

### Root cause

- `RunDirtyExport` starts one `std::async` worker per job and gives it a plain
  pointer to the job (`DataPacker/Source/Main.cpp:606-609`). The jobs belong to
  the local `exportJobs` in `RunExportJobs` (`Main.cpp:691`).
- `WriteTemporaryExportFiles` opens and writes the temporary manifest before it
  waits for the first worker. The first wait is `mFuture.get()`
  (`Main.cpp:552`). An exception before it is outside the per-job `try`
  (`Main.cpp:550-575`), so it leaves `RunExportJobs` and destroys the jobs.
- Destroying a job does not wait for its worker in time. C++ destroys the
  members of a derived class first and then the members of its base class in
  reverse order of declaration. The wait happens in the destructor of
  `ExportJob::mFuture` (`DataPacker/Source/ExportJobs/ExportJob.h:47`). By then
  the members of the derived job, for example those at
  `DataPacker/Source/ExportJobs/ExportScene.h:76-82`, and
  `ExportJob::mHeaderAndData` (`ExportJob.h:62`), which holds the worker's
  output, are already gone. `ExportJob::RunExport` uses that output until its
  end (`DataPacker/Source/ExportJobs/ExportJob.cpp:288-311`).

The proven trigger is a temporary manifest that fails to open or to take its
first write (`Main.cpp:535-542`). The stream then has its fail state set, so
`tellp()` returns -1, and the `ASSERT` in `common::AlignOutputStream`
(`Common/DataFile.h:40-51`) throws `std::runtime_error` in Release too
(`common::Assert`, `Common/ErrorUtils.cpp`). The stream itself does not throw.

A second trigger is possible but not proven: `std::async` may throw when no new
thread can start, after earlier jobs have already started. The C++ standard
allows this, but what the shipped MSVC runtime does is not established. No part
of this Plan depends on it.

## Design

Required result: once `RunDirtyExport` has started a worker, no exception can
destroy that worker's job before the worker has finished.

The smallest correction lies between the launch loop and the end of
`WriteTemporaryExportFiles`. The code shape is left to the implementing session.
The author recommends a scope guard in `RunDirtyExport`, set up before the
launch loop, that waits for every future that is still valid when the function
exits. It covers both triggers above and any later exception source in one
place. On the normal path every future has already been consumed by `get()`, so
the guard has nothing to wait for.

These shapes do not meet the required result:

- Moving `mFuture` to the end of `ExportJob` protects the base members only. The
  members of the derived job are still destroyed first.
- Opening the manifest before the launch loop removes the proven trigger only.

### Risks and invariants

Risk tier: Tier 3, threading: the change alters when worker threads have
finished relative to the destruction of the data they use.

Keep these behaviors:

- Workers still run in parallel, and their results are still written in job
  order.
- Each failed job is still collected and reported once in the aggregate
  diagnostic, and the run summary counts do not change.
- The first exception still ends the run and is the one reported. An exception
  held by a worker's future neither replaces it nor ends the process.
- A failed run still takes as long as its slowest started job, as it does today
  through the future destructors.
- No chunk, manifest or pack byte or layout changes, so no version changes.
  Determinism, the Frame CRC, the wire format, saves and replays are not
  affected.

## Critical files

- `DataPacker/Source/Main.cpp`
- `DataPacker/Source/ExportJobs/ExportJob.h`

## In scope

- `RunDirtyExport` and `WriteTemporaryExportFiles`: the region from the launch
  loop to the first wait, and the waiting on exit.
- `ExportJob`: only a member the chosen shape needs for that wait.

## Out of scope

- The publish order and its recovery (`PublishManifestAndPack`,
  `PublishPendingExports`).
- `ExportJob::RunExport`, the derived jobs' export code, and the cache.
- `common::AlignOutputStream` and its `ASSERT`, and reporting a failed manifest
  open in a different way.
- Cancelling started workers, and limiting how many run at once.
- Unit tests and new harness commands.

## Acceptance criteria

1. Reading the finished code shows that, for a temporary manifest that fails to
   open or to take its first write, every started worker has finished before any
   member of any job is destroyed.
2. The same reading shows this for an exception thrown from any point between
   the start of the first worker and the last `get()`, including from inside the
   launch loop.
3. Reading the finished code shows that each behavior listed under
   `### Risks and invariants` still holds.
4. DataPacker Release builds, and a run that exports or republishes at least one
   type succeeds.

## Notes

- No ordinary run reaches the failure, so criteria 1 to 3 are settled by reading
  the code. The supplied evidence records no reproduction.
- The order of destruction, the wait in the future's destructor, and the -1 from
  `tellp()` were checked against the C++ standard draft: `[class.dtor]`,
  `[futures.state]` and `[ostream.seeks]`.
