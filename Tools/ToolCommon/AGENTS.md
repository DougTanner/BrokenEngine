# ToolCommon

Internal Windows and coordination support compiled directly into both tool
executables. It provides shared resource, encoding, token, process-execution,
and lock-storage primitives, but no command entry point or tool-specific lock
policy.

- Keep this code independent of socket transport, repository workflows, and
  command dispatch; those contracts belong to AgentHarness and WorktreeCli.
- AgentTools is the collective name for the two tool executables, AgentHarness
  and WorktreeCli — a former single tool that was split.
- The AgentTools intentionally build without a precompiled header. Put shared
  standard-library and third-party consumption headers in `ToolCliCommon.h`;
  keep library implementation headers local to their implementation units when
  applicable.
- Keep `WorktreeCli.vcxproj` and `AgentHarness.vcxproj`, including their
  filters, synchronized for every shared source or header.
- Which tool the code is compiled into decides which coordination mechanism it
  uses, and that tool validates its arguments before calling the shared locator
  and storage helpers.
- Every raw Win32 file call and every direct `std::filesystem` operation on a
  coordination path passes its path through `ExtendedLengthPath`
  (std::filesystem forwards paths to Win32 unchanged), which normalizes an
  absolute drive path before applying the extended-length prefix; the prefixed
  form is an argument to the OS only, never logged, persisted, or hashed. Use
  `ReadBinaryFile` and `WriteBinaryFile` for binary coordination files.
- Coordination supports only local drive-letter checkouts. The logical key that
  is persisted, hashed, and handed to Git has no network-share (UNC) spelling,
  so canonicalizing a directory whose OS final path is a UNC form fails with a
  diagnostic instead of producing a key.
- `RunProcess` isolates child handle inheritance via
  `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` (whitelisting only the child's stdio
  handles) so concurrent worker launches never inherit peer pipe handles.
  `RunProcessOptions` supports `uiFlags` (`kuiRunProcessMergeStandardError`,
  `kuiRunProcessKillOnJobClose`, `kuiRunProcessNoWindow`, and
  `kuiRunProcessLowPriority` for `BELOW_NORMAL_PRIORITY_CLASS` on
  `CreateProcessW`, keeping the Job Object kill-on-close only),
  `removedEnvironmentPrefix`, `environmentOverrides` (present values set/replace
  case-insensitively; `std::nullopt` removes inherited variables), and
  `optionalDeadlineUtcTicks` (the wall-clock time at which the child's whole
  process tree is ended; without it, `RunProcess` waits without limit).
  `RunGitWithOptions` forwards those options to `git.exe`.
