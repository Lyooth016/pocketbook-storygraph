# Optional PocketBook launcher icon

These files are **optional** and are not needed to run the app. The icon method comes from community PocketBook desktop customization documentation tested on Era firmware 6.8. It has **not been confirmed on U710 firmware 6.11.2124**.

- `pocketbook-storygraph.bmp`: normal icon, 106×128, 8-bit BMP.
- `pocketbook-storygraph_f.bmp`: focused/tapped icon, same format.
- `preview.png`: side-by-side preview; do not copy this PNG to the PocketBook as the launcher icon.
- `view.json.fragment`: the application entry to merge into your existing configuration.

## Install carefully

1. Back up `/mnt/ext1/system/config/desktop/view.json` before editing it. Also keep a copy of the working app and your `library.csv`.
2. Create `/mnt/ext1/applications/icons/` if it does not exist.
3. Copy both BMP files into that directory, preserving their names.
4. Open the **existing** `/mnt/ext1/system/config/desktop/view.json` in a text editor. Do not replace the whole file with the fragment.
5. Under its `applications` object, add the entry from `view.json.fragment`, or edit the existing entry for this app if one is already present. If your launcher already uses a different `U_...` key for this app, keep that existing key rather than creating a duplicate.
6. Add `"U_pocketbook-storygraph"` to the `apps` array of the desired group under `view → groups`, such as `@General`. Skip this step if the key is already listed in a group.
7. Validate the edited JSON, save it, eject the PocketBook safely, and restart the device.

Example application entry:

```json
"U_pocketbook-storygraph": {
  "path": "/mnt/ext1/applications/pocketbook-storygraph.app",
  "title": "StoryGraph",
  "icon": "/mnt/ext1/applications/icons/pocketbook-storygraph.bmp",
  "focused_icon": "/mnt/ext1/applications/icons/pocketbook-storygraph_f.bmp"
}
```

Example group entry:

```json
"apps": [
  "U_pocketbook-storygraph"
]
```

Keep any other applications already present in that array. JSON commas and brackets must remain valid.

If the launcher displays an error or the icon does not appear correctly, restore your backed-up `view.json` and restart. Removing the two BMP files and restoring the configuration does not affect the app or its reading data.

Regenerate the images from the repository with:

```sh
python3 tools/generate_launcher_icon.py
```
