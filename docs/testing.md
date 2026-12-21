# Testing

Build first, then run all checks from the same shell:

```
cmake --build --preset x64-release
ctest --preset x64-release
```

`i18n` and `smoke` need Node.js 24. `smoke` is skipped while PicoTorrent is running, and `ctest` still exits with 0.

## Rules

- `PicoTorrentLogic` uses only the standard library and, where needed, `Windows.h`
- Expected values come from the rule a test describes, not from the current output of the code
- A new test must fail when the code it covers is broken on purpose
- Unit tests use no mocks, sleeps, network, or files outside `build` and the temp folder
- A failing test is fixed in the code, not by weakening or skipping the test

## Not checked

- How the interface looks
- Anything that needs peers or trackers
- Dialogs
