# Working on OpenXtraflame

OpenXtraflame drives real pellet stoves: fire, smoke, someone's home. When speed and safety disagree, safety wins.

French is the project's working language for comments and docs; identifiers are in English. Issues and pull requests are
welcome in French, English or Italian.

## Code Review Rules

Report a finding only if it can hurt a user, a stove or the project. Say what goes wrong, and in which case.

### The stove comes first

- No command reaches the stove on its own. Switching on, switching off, resetting an alarm or writing EEPROM follows a
  user action, a saved schedule or a documented rule, never a boot, a reconnection, a retry or a default value.
- A register address, bound or scale that nobody has read on a real stove is marked as such (`status` in
  `stoves/<id>.json`: `verified`, `module_table` or `reported`). Never present it as confirmed, in the code, the
  interface or the docs.
- An unknown or unreadable value is shown as unknown. It is never replaced by zero, by the last value without saying so,
  or by a plausible guess.
- Writes stay inside the bounds declared for that stove type. EEPROM is written only when the value changes.

### One fact, one place

- A board is declared in `boards/<board>.json`, a stove type in `stoves/<id>.json`. No pin, address, bound or model name
  hard-coded elsewhere. Generated files are never edited or committed.
- Domain values are named constants or enums, not string literals compared by hand.
- Shared interface components live in `ui/shared` (isno-ui). They are used from there, never copied into `ui/src`.

### Interface

- TypeScript in strict mode. Prefer `satisfies` to `as`.
- Every visible text exists in all the languages of `ui/src/i18n`.
- No `alert`, `confirm` or `prompt`: confirmation happens in the page.
- The look follows OpenProfalux: same components, spacing and behaviour.

### Memory and reliability

- The ESP32 has little free memory. Flag large stack buffers, a second TLS connection opened at the same time, and
  allocations whose failure is not handled.
- A failed update must leave a stove module that still starts.

### Privacy

- No password, token, serial number, Wi-Fi name or home address in the code, the logs, the tests or the screenshots.

### Tests

- A fixed bug comes with a test that fails without the fix.
- `sh firmware/test/run.sh`, `python3 tools/gen_stoves.py --check` and `npm test` in `ui/` pass.

## Merging

Every pull request gets a Codex review. It is merged once Codex has no remarks left on the latest commit and the checks
are green. Releases are published by @Shad107: isno.fr and the ISNO hub offer them to users automatically.
