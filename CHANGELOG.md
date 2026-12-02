# Changelog

## Unreleased

These changes are not in the 0.1.1 runtime archive that Plebian-OS 0.2.3 pins.

- The Game Room's pinball machine opens Kilix Pinball from a local build
  (`$ZELL_PINBALL`, `PATH` or the default checkout), its backglass lights
  chasing while Kilix stands at it.
- The Game Room has a fish tank with six live fish; it opens Kilix Fishtank.
- Kilix Solitaire plays in a window inside Zell from the card table, with
  the mouse. Zell's floating terminal now sends cursor keys in application
  mode when a program asks, forwards mouse clicks and drags as the program
  asked (SGR or X10), draws the card suits itself, and can run a game
  without its tab bar; double Escape closes a game window.
- The Game Room has a card table for card games, starting with Kilix
  Solitaire, and the potted plant uses its painted art.
- The Arcade setup screen moved to the wall left of the arcade cabinets.
- The Game Room has a potted plant whose leaves sway; it opens Plant Grower.
- The Game Room's pool table is a station that opens Kilix Billiards in a new
  tab, from `$ZELL_BILLIARDS`, `PATH` or the default checkout.
- The Game Room's arcade monitors show the assigned game's attract screen on
  a small CRT, with its title and a blinking PRESS START / INSERT COIN. Games
  without art get a generic starry screen.
- d3's Pong menu also offers Kilix Pong's other model players: Needle 2,
  Needle 3, LFM2 and Qwen 3.5 0.8B on llama.cpp.
- The Librarian opens documents in kilix-pdf, where you stopped: Continue
  reading, Recently read, browse labels with type and page, and a per-document
  menu. Other formats are converted to a cached PDF first. `KILIX_PDF_VIEWER`
  names the viewer and is carried into new tabs.
- The Librarian can summarize a book or document with a model you choose
  from the same list as Byte, in kilix-harness's read-only sandbox, and shows
  it in the Librarian's panel.
- Talk to Byte: press Enter beside him for Talk, Summarize a log, or Never mind. He stops and faces Kilix while you talk, answers typed questions in his speech bubble and a scrollable panel, and says when his brain is offline. Summarize a log lists the log sources and models from `kilix-npc-llm logs list` without pausing the cave, then runs the summary you pick and shows it in his panel as it is written. `ZELL_BYTE_LOGS` sets the logs command.
- Stop Kilix at the rocks and lanterns around the Game Room floor. The stairs between them stay open.
- Draw the Game Room's chess table, stools, pool table and pinball over Kilix only when he stands behind them. The left stool's front leg now stands behind the rock instead of on it.
- Hop up onto the Game Room's right stool at the chess table to play Chess Bash. Zell installs Kilix's pinned build the first time, then opens it in a new tab. Enter on the stool plays again, and walking away hops down.
- Open PuzzLLM from the middle arcade cabinet in the Game Room, as well as from the Workshop hatch.
- Play Terminal Lander from the Game Room's left arcade cabinet and Bashed Earth from its right one, through Kilix's pinned builds.
- Dialogue portraits: Byte, d3, every staff member and Kilix now speak beside a framed portrait in their menus, talk panels, station windows, the wizard's answers and the NPC speech bubbles. Small windows drop the portrait and keep the text.
- Meet d3, an extreme gamer who wanders the Game Room (Byte's NPC code, now shared by both). Press Enter beside him to talk, or to play Kilix Pong against a d3 decision model you pick (d3:2b recommended). The match opens in a Kilix tab, its result is recorded with `kilix-npc-llm scores record`, and d3 reacts to it the next time you are in the room. A cabinet set to Kilix Pong offers the same match. Needs a kilix-pong with the d3 player via `ZELL_PONG`; `ZELL_D3=off` removes him.
- Choose what each Game Room arcade cabinet plays at the new Arcade setup screen on the wall left of the cabinets: any game that is on in `kilix games list`, or PuzzLLM, with Restore the default games. The cabinets launch and label the chosen game; without a saved choice they keep Terminal Lander, PuzzLLM and Bashed Earth.
- Walk around the Game Room's furniture. Collision now follows each piece's footprint, so the floor behind the chess table and the stool, and around the pool table, is open. Each piece covers Kilix only where it stands nearer than his feet, so a leg in front of him hides his side while the table behind him stays under him.
- Use Bonsai Image Generation from the desk computer in the Meditation room, in front of its right bench. Enter beside it, or a click on it, opens the Bonsai Image composer in a new tab. If the Bonsai programs are missing, Zell runs `kilix bonsai --install-only` first. The desk covers Kilix when he walks behind it.

- Preserve symbolic links during Porter file operations and Vault restores. Backup verification also reports extra files in a snapshot.
- Keep tasks, local library references, and DJ subscriptions in sync across open tabs.
- Keep theater input with the remote or browser while it has focus. All remote controls and file pages are reachable in short panes.
- Fit the Messages filters, update actions, and expanded maintenance terminal in the smallest supported panes.
- Keep the Laundry launcher selection in range when a mounted drive disappears.
- Keep station helpers, side-room shells, and theater controls available when the installed game is upgraded during play.
- Add a dice-marked trapdoor to the Workshop that opens the current PuzzLLM in a Kilix tab.
- Move the Command Center tunnels to the lower corners. Walk straight left from the landing for two panes or right for four. The jeweled bronze frame and its live screens span the full width of the room above them.
- Make all four Command Center floor panels solid. Kilix can use the controls from the front and walk around either end.
- Register quick directional taps between frames, including Shift taps and arrow taps on the pane-room walkways.
- Keep walking and running at the usual sideways pace when moving diagonally against a wall or floor panel.
- Remove the Laundry staircase and its marker. Walking off the south edge returns Kilix to the Laundry hatch.
- Keep the last 80 stamina remarks in Messages across restarts. The Stamina filter shows the process names from the original speech bubbles.
- Skip saved messages with invalid timestamps so valid entries and live vitals keep updating.
- Apply conversation-history changes to open stations in every tab. Clearing the journal waits for any station report or Wizard reply already being saved.
- Run immediately with Shift and steer while running. Increase walking and running speed throughout the desktop.
- Add expiring process-load speech bubbles, a Messages history and an Updates panel with live maintenance terminals.
- Equip Kilix with a bronze fire-cat shield on the standing and walking sprites.
- Fill the Command Center wall with six interactive NeuroTerm shells. Center Mana above its shell, group four black-glass controls on the floor, and place the staff along the south edge.
- Keep typed and pasted text in order in the launcher, Wizard, station prompts and theater fields when several keys arrive in one frame.
- Keep the launcher connected to a custom runtime after staging or relocation. Upgrades preserve the installed game if activation fails and refuse an unrelated destination.
- Use the selected Neuronte and display checkouts in source-built terminals. The packaged executable also finds its renderer files when started directly.
- Select the first 16 usable glyph bundles by filename even in directories with hundreds of listed bundles.
- Keep the stone rims of the game room, movie theater, meditation and library hatches in place as their lids open and close.
- Give the Command Center, Vault, Workshop and Laundry hatches raised lids and visible stairs. All eight cave hatches accept Enter nearby or a click.
- Set the Command Center and Laundry lids into the same stone surround as the Workshop, at its closed and raised angles.
- Keep the health tests independent of the machine they run on. The combined health test read the live restart check and failed wherever a newer kernel or driver was waiting. A second test covers the restart cap.
- Compile the Neuronte objects again when a build names another Neuronte checkout or weights file. The earlier build kept the objects from the previous checkout.
- Name the Neuronte commit 0.1.1 was reviewed against, and say where the release carries Zell.
- Take soft-raster out of the Neuronte programs. Their pixel buffer, frame clear, flat fill, RGBA packing and PPM writer were first moved to `src/canvas.c`, adapted from soft-raster with its notice (a later entry says where they are now), which gives the same bytes as soft-raster did. The raster build is unchanged.
- Draw the stair marker and the floating window's close button from Neuronte characters in the Neuronte build. Both were drawn by soft-raster's triangle and line. The marker sits within a pixel of where it was. The cross is slightly bolder and can sit half a pixel off the button's middle, because its cell is placed on whole pixels.
- Add Byte, a wandering computer geek in the cave. A `kilix-npc-llm ambient` brain picks where he walks and what he says in a speech bubble; without it he wanders on a timer. Kilix cannot walk through him. `ZELL_BYTE=off` removes him, and `make install` installs his character document, `byte.json`.
- Show the later staff the way the first six are shown: no name until Kilix stands beside one, then the glow and the name. The ten operating-system staff, and the Git Wizard, Pilot and Key Master downstairs, carried a name tag all the time. The three who stand in the cave also get the floor shadow the first six have.
- Move the Neuronte programs' canvas into the `neuronte-sdk` module, for the 0.2.4 line. `src/canvas.c` now only carries Zell's canvas struct across to `nsdk_canvas_*`; the build compiles that module's one canvas source (`NSDK_DIR`), and the runtime gains `licenses/neuronte-sdk`. Frames are the same bytes as before. A release that pins Zell after this change must pin a `neuronte-sdk` that has the canvas and add the licence file to its package list. The build records which `neuronte-sdk` checkout the canvas objects came from and compiles them again when another is named.
- Take the stairs out of the Command Center. Kilix leaves by walking off the bottom of its floor, anywhere along it; nothing marks the edge. The Key Master moves to the bottom right corner, with his name and hint above his head so the status bar does not cover them. The Vault and Workshop keep their painted stairs.
- Add two pane rooms to the Command Center. The left room contains two side-by-side panes and the right room contains four. A pane room is one Kilix tab filling the whole Zell pane with no border; click a pane to type into it. The plain arrow keys move Kilix; with Shift, Ctrl or Alt they go to the pane. A thin green line in the corner he came in by is the way back. The shells run in `tools/zell_panes.py`, painted by the Neuronte display library; they start the first time Kilix enters, in the home folder, and stay running while he is elsewhere until Zell closes. They are not Kilix windows: they carry none of Zell's window identity and do not appear in Kilix's window list. A shell that ends, or fails, is started again; the others keep running. The runtime archive gains `tools/zell_panes.py`.
- Give the pane rooms a walkway and title bars. A pane room is now as wide and high as the Zell pane (up to 3840x2160); the other rooms keep the 1600x1000 cap. Kilix walks along a walkway across the top, where each pane has a button for every coding agent found on PATH; pressing one (a click, or Enter or Space while Kilix stands on it) types that agent's command into the pane's shell when the shell is at its prompt, and says the pane is busy when it is not. Each pane has a title bar with what runs in it, Zoom and Restart (a second click within three seconds starts a new shell). A click on a pane or its title bar gives it every key, arrows included; a click on the walkway gives the keys back to Kilix. The green way back is at the walkway's end.
- Add the Command computer in the bottom left corner of the Command Center. Enter beside it opens a shell in the floating terminal, started in `tools/mana`, where `set-mana`, `show-mana` and `clear-mana` tell Zell by hand how much each provider has left. A value set by hand stands until it is cleared, set again, or a good automatic reading is taken after it; the Mana console and the MANA bar show it. The runtime archive gains five files: the three scripts, their notes and `tools/zell_mana_manual.py`.
- Install Claudex on first use. When *Read mana now*, a usage page or the wall clock's mana check finds no Claudex, Zell asks Kilix to install the catalog's pinned copy (`kilix app install kilix-claudex`) and then carries on. Zell also finds a copy Kilix installed earlier. Looking at readings and the automatic reading never install anything, and `KILIX_APP_AUTO_INSTALL=0` still refuses the install.
- Fix the Mana console losing its numbers. The room's monitor sent the three numbers and then a provider snapshot; a snapshot with no rows is three bare integers, was read as mana, and put `1 1 0` on the console every few seconds on a machine with no provider sources. The mana line now carries the word `mana` and is sent after the snapshot, so the console shows what the person set by hand, then a percentage the snapshot publishes, then Claudex's reading.
- Fit the Command Center across its whole width. A pane narrower than the room used to cut off the Key Master and the Command computer in the two bottom corners.
- Fix walking diagonally into a side wall at the bottom of the Command Center: Kilix slid off the bottom of the world instead of leaving the room.
- A mana value set by hand is retired for good by a good automatic reading taken after it. It used to come back once that reading went stale or a later reading failed, and the console and the MANA bar could disagree about it. `show-mana` applies the same rule.
- Keep two writers of the hand values apart with a lock, read a damaged `mana-manual.json` as nothing set, take a value dated ahead of the clock as set now, and give the Command computer's scripts the state folder's full path.
- The Command computer's terminal keeps its SHELL labels when it is minimised and restored from another station, and the Command Center's way out is no longer selected by Enter at one invisible point of the bottom edge.
- Move the Key Master's two lines to the strip under the AGENTS panel, right aligned beside him. Above his head they covered the right end of that panel.
- A mana value set by hand remembers the automatic reading it was set over, so that reading can never retire it, whatever the clocks said. A clock that ran fast and was corrected could delete a value set after the reading.
- The MANA bar and the Mana console take their numbers by one rule. What the person set by hand comes first; once a provider snapshot publishes any percentage, published percentages replace Claudex's readings for every provider, as the bar has done since provider snapshots were added; until then Claudex's readings are used, and a reading followed by a failed check is shown by neither. The bar also counts published providers the console has no place for.
- The automatic mana reading installs nothing even when the Claudex copy vanishes after it was seen. The room's monitor no longer waits while Kilix is asked about its copy: Kilix is asked beside it (with 30 seconds to answer, since it checks that copy's git checkout first), and the answer is used on the next look. Output from Kilix that is not a command's path (not text, a folder, a path no file system holds) is refused instead of ending the room's monitor.
- The console's snapshot and mana line go out in one write, and a damaged reading in Claudex's cache or a deeply nested `mana-manual.json` reads as nothing instead of raising.
- A value set by hand while the clock ran ahead is retired at once by a good reading written after it, rather than at the reading after that. A reading time too large for a number no longer stops the room's monitor, and the vitals tests no longer rewrite the provider state named by `KILIX_ZELL_STATE`.

## 0.1.1 — 2026-11-13

Rooms:

- Add the Vault and the Workshop downstairs, beside the Command Center and the Laundry. The four cave hatches match in size and spacing.
- Add a game room, a movie theater, a meditation room and a library through a second row of hatches. Each fits the pane between the top bar and the status line, and has a foreground layer Kilix walks behind.
- Fit every room on smaller panes with one transform shared by drawing, collision and clicking.
- Walk onto the stairs and behind standing things.
- Replace the coded room placeholders with generated backgrounds, doors, stairs, monitor frames, drive bins and floor panels. Git Wizard, Pilot and Key Master have their own four-frame animations.

Movie theater:

- Open a video file, a folder of videos, or an http or https page on the theater screen.
- Choose Chrome, Chromium or Firefox ESR for a page. A missing browser is installed in the floating terminal after a confirmation, and only the one chosen.
- Play, pause and queue videos. Each queued video keeps its own position; one source plays at a time.
- Show captions from a matching .srt or .vtt file in a separate caption bar. Embedded subtitle tracks are not read.
- Toggle fullscreen with F11 and leave it with Escape.
- Pop the active video out into the floating window and dock it back.

Staff and tasks:

- Add ten operating-system staff: Gatekeeper, Signalman, Porter, Laundress, Merchant, Herald, Timekeeper, Sentinel, Vault Keeper and Tinkerer. Their tasks run in private floating terminals and ask for a typed word before a change.
- Add Key Master, backed by kilix-secrets: set up, unlock, recover and lock the vault, save keys and logins, copy a field to the clipboard for 20 seconds, and launch a coding client with a saved key.
- Search every room's actions by name from the Tab launcher.
- Add a task board and opt-in conversation history on the Noticeboard. Key Master and terminal contents are never saved.
- Show each new notice on screen for eight seconds.
- Add a Workshop computer that opens a shell in the floating window, with a stool Kilix hops onto.

Command Center:

- Enlarge the five screens and show bounded text previews of their coding sessions, taken only from verified panes.
- Add the YOLO switch, which reads and saves Kilix's shared setting.
- Add the agent-updates switch: choose installed clients and update them in the floating terminal.
- Add the Mana console, which shows what each coding provider has left and reads again every 30 minutes unless that is turned off.
- Save Pilot fleets with their launch settings and startup instructions sealed in the vault. The saved file keeps references only, and older plaintext files are refused.

Cave:

- Show illustrated weather on the wall map from the weather widget's cached reading.
- Add three levers below the map for voice, dictation and music. DJ playback and the background track pause each other.
- Mount the Neuronte shell lever on the east wall. The shell follows later pane resizes and ends when its program exits.
- Give the DJ a text browser in the floating window for finding playlists and creators.
- Add minimize and maximize buttons to the floating window, with a bottom-row button that reopens it.

Fixes:

- Keep menu choices intact when a Mana reading arrives. Both used the same message letter, so a reading could select the wrong action.
- Keep the theater picture when folder browsing or a rejected file leaves the current video unchanged.
- Route automatic local-model questions to model names that are installed and supported.
- Make archive-only folders a per-machine setting. Nothing is reserved by default.

Packaging and tools:

- `make install` installs the Neuronte desktop, its helper scripts, font weights, terminal renderer, vault binaries, user service units and the `zell` command.
- `make runtime` writes a relocatable archive with an exact file manifest and dependency notices.
- Snapshots are written as PNG beside every PPM.
- The generated art is compiled as one file per source sheet.

## 0.1.0 — 2026-11-11

- Add Health/Mana/Stamina bars, health-hover reasons, OS-age and opt-in dirty-file penalties, and resource-sensitive movement.
- Add an interactive Neuronte PTY update window; token usage refresh remains explicit and shares Claudex's hourly cache evidence.
- Add downstairs Command Center and Laundry, five coding-tab screens, disk-capacity bins, Git Wizard and Pilot.
- Continue release integration on RC9 without changing frozen RC8 refs.

- Add Shift-held, boots-style running with a short charge, straight dash, dust, faster steps and collision stops.

- Add in-game disk-library guidance, file/folder indexing, search and refresh for music, books and documents.
- Install `zell` as the stable Neuronte launcher with helper scripts and bundled font weights.

- Add a reachable wall lever behind the shell computer that opens a Neuronte-rendered shell in a Kilix tab.

Station windows:

- Keep station menus, text input, confirmations, reports and file previews inside the cave.
- Add paged, filterable choices, scrollable reports and cancellable background helpers.
- Open interactive terminal tools in separate Kilix tabs, preserving the cave.
- Test helper protocol, keyboard round trips, report routing and tab-launch errors.

DJ improvements:

- Open music in a separate Kilix Amp window, including cached audio from URLs.
- Follow creators and playlists, refresh videos/Shorts/streams, and track unseen uploads.
- Transcribe selected media alongside playback with CPU Whisper jobs, progress, cancellation and saved text.

Sprite corrections:

- Import PNGs as premultiplied ARGB to eliminate colored backgrounds and halos around transparent cutouts.
- Filter once at the fixed world display size, preserving antialiased edges without a second nearest-neighbor resize.
- Add staggered staff and hero idle motion, match the seven-tick walk cadence, and stop the walk cycle when movement is blocked.
- Verify premultiplied pixels and visible idle motion in both renderers.


- Newly illustrated cave desktop, green-clad Kilix firekitten, four-direction walk cycle and six staff characters.
- Work areas and two computers along the perimeter, with an open central floor.
- Fixed 1536×1024 world and following camera: resizing changes the view, not object sizes.
- Minimap, clock, interaction labels, scrolling station menus and Tab quick launcher.
- Archivist log search; Administrator settings, packages and services; Housekeeper health and cache cleanup; DJ media/playlists; Librarian books, OCR, documents and audiobook export.
- Separate Kilix TUI and shell computers that return to the cave. Wall map, notebook, voice control and clock.
- Preserve Ask-first one-shot local models, voice, reply scrolling and history. Detach question processes from the controlling terminal so replies stay inside Zell.
- Keep Neuronte split-v4. No Plebian-OS release manifest change.
