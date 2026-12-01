# CCTV Viewer

Qt Quick application in C++17 and QML, built with CMake. Video goes through the QmlAV submodule
(`src/qmlav`, FFmpeg). The target is Qt 5.15.2; a Qt 6 port is planned, so new code follows Qt 6
habits wherever 5.15.2 allows it.

Design notes of a module live in the `AGENTS.md` next to its sources (see `src/AGENTS.md`).

## Hard rules

- Never commit or push without explicit permission. Intermediate commits are `WIP: ...` and only on
  request. A feature branch is squashed into one commit when it is merged into `master`.
- Never modify the `src/qmlav` submodule without explicit permission. A macro or helper that belongs
  there is defined locally with a `TODO` to move it on the next submodule update.
- Do not touch `src/imports/CCTV_Viewer/Themes/Compact/*`.
- Never add `build/` to the repository. Scratch files, probes and temporary test hooks stay outside
  the repository.
- Keep the config backward compatible: the legacy keys and categories (`ViewportsLayoutsCollection`,
  `defaultAVFormatOptions`) and the preset JSON format (`size` and `aspectRatio` as
  `{width, height}`, `items: [...]` with per-item `columnSpan` and `rowSpan`).

## Build and test

```sh
cmake -S . -B <build> -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=<Qt>/gcc_64 -DCCTV_VIEWER_BUILD_TESTS=ON
cmake --build <build> -j
QT_QPA_PLATFORM=offscreen <build>/tests/test-viewport-layout-model
QT_QPA_PLATFORM=offscreen <build>/tests/test-viewport-layout
```

- A Debug build uses `-Werror` with a long list of warnings (`-Wfloat-equal`, `-Wold-style-cast`,
  ...). Both Debug and Release must build without warnings.
- A compile error leaves the old test binaries in place, and they still pass. Read the build output
  before trusting a test run.
- Run the layout tests with `QT_SCALE_FACTOR=1` and `QT_SCALE_FACTOR=1.5`; a `QWARN` in the output
  is a failure.
- `translations/*.ts` carry QML line numbers. When lines shift, refresh them with `lupdate` and
  include them in the change.

## Design principles

- Layout and behavior belong to C++; QML describes content. No per-frame work in QML.
- State is stored once. Do not keep a second copy of something that can be derived.
- Invalid internal data should crash (`Q_ASSERT`), not be swallowed. User-editable config data is
  the exception: it is normalized where it enters the application.
- Write short, dense code. No exotic techniques without agreeing on them first.

## Terminology

- A layout (`Layout`, «макет» in Russian) is the arrangement of the viewports of a preset: the
  window division plus the merges. It is never `Grid`, in public names, config keys and UI strings
  alike; `grid` is fine for internals.
- The window division is the size of a layout, columns by rows.

## C++

- `#include` order: own header, C, std, Qt by module (Core, Gui, Qml, Quick), third-party, project.
- Declare properties with the `QMLAV_PROPERTY*` macros (`src/qmlav/src/qmlavpropertyhelpers.h`), so
  that a header reads as an overview of the class. Plain `Q_PROPERTY` is for cases the macros do
  not cover. The macros switch access specifiers and end in `private:`, so they go before the
  explicit sections. A generated setter compares with `==`: a floating-point property needs
  `QMLAV_PROPERTY_DECL` and a hand-written setter.
- Initialize a member in its declaration, unless every constructor sets it: such a member gets its
  value in the constructor initializer list only.
- Split the logic of a class into nested private classes or structs in the same file.
- A constant that exists for readability is a local `const` variable, not a property or a member.

## QML

- Signal handlers declare their parameters explicitly (`onPressed: (event) => { ... }`); no injected
  parameters.
- `?.` does not exist in Qt 5.15.2; `??` does.
- A null guard is a ternary: `x ? x.prop : value`.
- At most one `?:` per expression.
- Parentheses when `&&` is mixed with `||`, and around a composite condition before `?`. No
  parentheses around a lone `!x`.

## Open questions

- **Signal noise from QML.** In the event-driven, declarative model of QML one change often arrives
  as several signals. Filtering the repeats is up to the consumer, but the project has no standard
  for it yet. Do not introduce a one-off solution; raise the question first.

## Comments

Code documents itself. A comment is for what the code cannot say: a local trap, a non-obvious
order of calls, a reason that would otherwise be "fixed" by the next reader. Design rationale and
invariants of a module go into its `AGENTS.md`, not into comments.

A one-line comment of a single sentence has no period at the end. A comment of several lines or
sentences is punctuated as usual.
