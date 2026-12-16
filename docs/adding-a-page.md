# Adding a page

Pages are modules listed in one registry. The rail, swipe order and page switching come from that list, so a new page touches two files.

1. **Create `firmware/src/pages/page_<name>.cpp`** with a `create(void* parent)` function that builds the page's widgets inside `parent` (an `lv_obj_t*` of 272×240). Use the tokens in `ui/theme.h` (colours, fonts, `ICON_*` glyphs, 40 px minimum touch targets) and the widgets in `ui/widgets/`.
2. **Register it** in `pages_register_all()` in `firmware/src/pages/pages.cpp`:

   ```cpp
   registry_add(PageInfo{"weather", "Weather", 0xE0A9 /* lucide codepoint */, 40,
                         create_weather, on_show_weather, on_hide_weather});
   ```

   `order` sets the rail position (lowest first; equal orders keep registration order). Titles are a single word, so they fit the 48 px rail. `on_show` and `on_hide` may be `nullptr`; use them to start and stop work that only matters while the page is visible.
3. **Get data from the bus.** Subscribe once in `create` with `bus_subscribe(Topic::X, callback, ctx)`. Callbacks run on the UI task, so they can touch LVGL directly. A new data source adds a value to `enum class Topic` in `lib/core/bus.h`; its service publishes from the UI task, after handing its state across through a queue.
4. **Show connection state** with `state_view_create(parent)` and `state_view_set(view, ViewState::…, "sentence")`. Use `Connecting` until the first data arrives. Use `Unavailable` (last values dimmed, with a sentence saying what to do) when a `StaleTracker` from `lib/core/stale.h` reports the source silent. Use `Live` otherwise.
5. **Drill-down views** go through `shell_push(view)` / `shell_pop()`. Create the view on `shell_content()`. The rail stays visible.

Pages are created the first time they are shown and kept alive afterwards, so keep each page's state small: there is no PSRAM.
