# Viewport layout

The layout of video viewports. Four classes, tested by `tests/tst_viewportlayoutmodel.cpp` and
`tests/tst_viewportlayout.cpp`.

| Class | File | Role |
|---|---|---|
| `ViewportLayoutItem` | `viewportlayoutmodel.h` | One cell: what its viewport shows and how many cells it takes |
| `ViewportLayoutModel` | `viewportlayoutmodel.h` | One preset: a table of items, its size and aspect ratio |
| `ViewportLayoutCollectionModel` | `viewportlayoutcollectionmodel.h` | The ordered list of presets |
| `ViewportLayout` | `viewportlayout.h` | The Quick item: delegates, pixels, selection, focus, full screen |

## Who is responsible for what

- **The item** holds whatever it is given and normalizes nothing. `url` is the stream shown in
  the layout, `altUrl` is the optional full quality stream, and `useAltUrl` controls whether it
  is used when the viewport is expanded.
- **The model** stores the state, normalizes the spans and offers the operations on them.
- **The layout** owns everything that is not persisted: selection, the current viewport, full
  screen, focus, delegates and pixel geometry. It trusts the model blindly and only asserts
  (`Q_ASSERT`) that the spans are normalized.
- **Application-level restrictions** live in the layout, not in the model. Example: the model can
  merge all of its cells into one viewport, the layout does not offer that.

## Indexes and coordinates

- C++ works with `QModelIndex` and `QPersistentModelIndex`. The flat row-major `int` index exists
  only at the QML boundary: `currentIndex`, `fullScreenIndex`, `selectedIndexes`, `indexAt()`,
  `itemAt()`, `model.get(index)` and the delegate's `index`.
- A flat index of the layout is that of an anchor, the top-left cell of a viewport; `-1` means
  none. `indexAt()` and `itemAt()` resolve a covered cell to its anchor, and `selectedIndexes`
  lists viewports, not cells.
- Cells: `QRect` is in cell coordinates (x = column, y = row), `QPoint` is (column, row), `QSize`
  is (columns, rows) or (columnSpan, rowSpan).
- Pixels: `QRectF` and `QPointF`, local to the layout.

## Items and their signals

- Every property is persisted with the preset.
- Every property has its own NOTIFY. A NOTIFY shared by a group was tried and rejected: a QML
  binding subscribes to the NOTIFY, so one write re-evaluated the bindings of the whole group.
- Every property belongs to a group, declared with `Q_CLASSINFO("<property>", "geometry")` after
  the property block. A property that is not listed is content.
- The item constructor wires the signal of each property to the signal of its group:
  `geometryChanged()` or `dataChanged()`. The model listens to these two only.
- `clear()` resets content to the defaults and keeps geometry: Delete empties a merged viewport
  without unmerging it.
- Saving, loading and `clear()` are loops over the meta-properties of the item. A new content
  property is one line in the header.

## Model

- One role, `layoutItem`. The model never emits `dataChanged` and has no `setData`: the properties
  of an item notify on their own, and the item in a cell stays the same.
- QML sees `get(int)`, `resize(size, policy)` and the properties. Merging, `span()` and
  `fromJSValue()`/`toJSValue()` are for C++.
- Signals have two levels. A fact is emitted where it happens: `sizeChanged`, `aspectRatioChanged`,
  `spansChanged`, and `dataChanged` of an item. `changed()` is the role: something persisted has
  changed, which is what saves the config.
- Every fact is connected to `changed()` in one place, the model constructor and `createItem()`. An
  operation never emits `changed()` itself.
- `changed()` comes at least once per change, not exactly once. Coalescing is up to the consumer.
- The collection follows the same scheme. Its facts are `rowsInserted`, `rowsRemoved` and
  `modelReset`; the constructor connects them to `countChanged` and `changed()`. A reset announces
  the count even when it is the same.
- `m_itemsEchoGuard` is set while the model writes the items itself (`setSpan()`, loading): their
  signals are then the echo of its own writes, and it announces the result once.
- `CropPolicy::Keep` hides cropped cells instead of removing them: `m_grid` can be larger than the
  size, and the cells come back when the grid grows. Model indexes address the active size only.
- Kept cells are not saved, on purpose: the config would retain stream URLs with credentials that
  the user believes are deleted. They live until the application exits.
- `CropPolicy::Discard` leaves nothing beyond the new edge of a dimension that shrinks, including
  cells kept by earlier calls. It does not touch the other dimension.
- Writing `size` always keeps; `resize()` is the only way to pass a policy.
- The collection owns its models through `QObject` parenting; `m_models` supplies their order.

## Spans and merges

- A viewport takes the cells to the right of its own and below it. A merge is stored once:
  `columnSpan` and `rowSpan` of the top-left item (the anchor). There is no separate list of merges
  and no `visible` flag.
- Normalized means: every span is at least 1x1, stays inside the grid and does not overlap another
  merge; covered cells and cells outside the active size are 1x1.
- `normalizeSpans()` is one row-major pass in which the first merge to take a cell keeps it. A
  merge that fails becomes 1x1; it is never trimmed to fit, and it does not come back when the grid
  grows again.
- Normalization is stateless. It runs on load, after every span write and before a resize.
- The spans are normalized by the time any model signal is emitted.
- Merging terms follow spreadsheets. `merge()` absorbs the merged viewports inside the rectangle
  and refuses a rectangle that would cut one. `unmerge()` takes the anchor. `toggleMerge()`
  unmerges a rectangle that is exactly one merged viewport and merges any other.

## Layout

- One delegate `Item` per viewport; a covered cell has none. The layout controls the geometry and
  the z of a delegate. `m_tiles` are row-major slots for the last synchronized size.
- The delegate plays `url` in the layout when `useLowQualityStreamInLayout` is on, and uses
  `altUrl` when it is expanded or fills the whole layout. With the layout setting off, `altUrl`
  is also used in the layout when it is set. `alwaysUseAltUrl` keeps one viewport on `altUrl`
  in the layout; it overrides `useAltUrl` for that viewport.
- With `stopBackgroundStreams`, the other delegates stop their players while a viewport is
  expanded. The setting is off by default. `Player.playing` drives loading on its own, so the
  delegate binds it to visibility; a hidden slot can still preload underneath the visible one.
- Each delegate owns two players: `lowSlot` shows the layout stream, `fullSlot` the full-quality
  one. The incoming player loads while the outgoing one stays visible and takes over on its first
  frame (`hasVideo`), so expanding never shows a black tile. `InvalidMedia`/`NoMedia` while a swap
  is pending aborts it, clears `useAltUrl` and `alwaysUseAltUrl` for that viewport and keeps the
  visible stream; `fullFailed` keeps `wholeLayout` viewports on the layout stream until the user
  retries. A swap without a picture is abandoned after 15 s.
- The context of a delegate exposes `index`, `row`, `column` and `model`. `model` is the
  `ViewportLayoutItem` of the cell; it is the context object as well, so its properties are
  available unqualified. Nothing is copied.
- The layout expects an axis-aligned, unscaled place in the scene, and it does not mirror: column
  zero is always on the left.
- The cells are fitted into the rectangle of the layout, centered, keeping the aspect ratio. Their
  boundaries are snapped to device pixels.
- The cell-to-viewport map (`Viewports`) is rebuilt synchronously on `sizeChanged` and
  `spansChanged` from `span(index)`. Delegates follow lazily, on polish.
- When the viewports change, the selection collapses to the current viewport and focus follows it.
  After an unmerge the top-left viewport stays current.
- The selection is a range between two endpoints. The endpoints are physical cells: inside a
  merged viewport they keep the row or column that keyboard navigation continues along. The rest
  of `Selection` is derived from the endpoints and the viewports.
- The state is assigned silently and announced afterwards (`refreshState()`), both in the layout
  and in the attached objects.
- `clearSelection()` leaves no current viewport: it clears the selection and the focus, and exits
  full screen. Writing `-1` to `currentIndex` is the same.
- Full screen expands the existing delegate over the whole rectangle of the layout item, the bars
  around the cells included; the picture fits itself inside. A viewport that is alone in the layout
  refuses: there is nothing to expand over. A write to the attached `fullScreen` is a request,
  which the layout can refuse.
- `toggleMerge()` unmerges a merged viewport selected on its own and merges any other selection.
  It leaves the focus of the layout on the result; the active focus is up to the caller.
- A layout of a single viewport has it current without a click.
- An item can die before its delegate. The delegate data connects to `destroyed` before it creates
  the context, and sets `model` before the context object.

## Picture zoom and pan

- `Viewport` clips and transforms `contentItem`; its selection border stays outside that transform.
  Ordinary mouse input still goes to `ViewportLayout`.
- The picture rectangle is measured in fractions of the viewport size, so a resize preserves the
  zoomed region. Wheel zoom is animated; Ctrl+left drag moves the visible picture directly. Pan is
  bounded by the scaled content, and a hidden viewport resets its transform.
- `contentZoomEnabled` is true for an expanded viewport or a 1x1 layout. The first wheel step up
  otherwise expands the viewport at 1×. Zooming out stops at 1×; a further step down exits full
  screen through `clearSelection()`, the same as Escape.

## Presets and the config

- The config is read once, in `Component.onCompleted`, and never re-read. The `changed`
  subscription is connected before loading, so normalized data is written back at once.
- There is always at least one preset after loading, even with a hand-edited config, so the
  current layout is null only while the window is being created.
- A preset without a usable size becomes the smallest square that holds its items.
- Values are kept as they are in the config, except the spans. An out-of-range `volume` reaches the
  player unchanged.
- Not handled on purpose: a root that is not an array, and an upper bound for the size.
- Do not widen the sidebar size pattern `^[1-9][x][1-9]$`.
