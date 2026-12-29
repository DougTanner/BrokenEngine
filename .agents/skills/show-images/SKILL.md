---
name: show-images
description: >-
  Show existing image files to the user in ImageGlass: copy only that set into
  its own new folder under `Temp/` and open the first image, so the user browses
  the rest there. Use automatically in the main session whenever the user asks
  to see images, such as screenshots, renders, or textures, or a reply asks the
  user to look at, compare, or choose between image files. Do not use inside
  subagents, merely because work produced images, for diagrams or explanations
  (`/external-show-me`), or for rendered engine visual sign-off.
allowed-tools: [PowerShell]
---

# Show Images

## Purpose

Put a set of image files in front of the user in ImageGlass, where the user
browses the whole set from one opened image.

## When to use

- The user asks to see images, such as screenshots, renders, or textures.
- A reply asks the user to look at, compare, or choose between image files.
- Exclusions: never inside a subagent, which returns the image paths to the main
  session instead; never merely because work produced images; never for a
  diagram or explanation, which
  [`/external-show-me`](../external-show-me/SKILL.md) owns; never for rendered
  engine visual sign-off, which
  [`visual-verification.md`](../../references/visual-verification.md) owns.

## Steps

1. List the images the user should see, in viewing order. Done when the list
   holds every image of the set and no other.
2. From the worktree root, run this as one PowerShell call, with one `Copy-Item`
   line per image. `<slug>` names the set, and each `<label>` says what that
   image shows; both use lowercase letters, digits, and hyphens. Done when the
   call ends without an error.

   ```powershell
   $folder = (New-Item -ItemType Directory -Path 'Temp\show-images-<slug>' -ErrorAction Stop).FullName
   Copy-Item -LiteralPath '<image path>' -Destination "$folder\01-<label>.<ext>" -ErrorAction Stop
   Copy-Item -LiteralPath '<image path>' -Destination "$folder\02-<label>.<ext>" -ErrorAction Stop
   Start-Process ImageGlass.exe -ArgumentList "`"$folder\01-<label>.<ext>`""
   ```

3. Reply with the folder path and what to look at, calling each image by its
   file name in that folder. Done when the reply holds both.

## Rules

- Give every set a new folder, because ImageGlass browses every image in it:
  when `New-Item` reports that the folder exists, choose another `<slug>`.
- Start `ImageGlass.exe` by name as above; opening an image through its file
  association can start a different viewer.
