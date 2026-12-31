# EyeBreak

A tiny Windows app with a cute pet that lives on your desktop and reminds you to rest your eyes.

It follows the **20-20-20 rule**: every 20 minutes, look at something 20 feet (6 metres) away for 20 seconds. You can also add your own reminders, such as drinking water, stretching or taking medicine.

![A reminder from the desktop pet](docs/reminder.png)
![The break screen](docs/break.png)

## Features

- **Very light.** One small `.exe` written in plain C. It uses no processor time while it waits.
- **A pet on your desktop.** It sleeps quietly until you hover over it, click it, or a reminder is due.
- **Four pets:** Puppy, Cat, Bunny and Panda, or "Surprise me" for a random one. All are drawn in code.
- **Calm break screen** on every monitor, with a 20-second countdown and a soft sound at the end. It never takes keyboard focus from your work.
- **Your own reminders** (up to 20), with 23 scenes. The scene is picked from the words you type.
- **Polite.** It waits while you watch a full-screen video, play a game or present. The countdown restarts when you come back from a break of 5 minutes or more, or after the PC was locked or asleep.
- **Private.** No internet access, no account, no tracking.

![The pets](docs/pets.png)
![What the desktop pet does](docs/desktop-pet.png)
![The reminder scenes](docs/scenes.png)

## How to use

1. Download `EyeBreak.exe` from **Releases** and put it in any folder. There is nothing to install.
2. Run it. Your pet appears at the bottom right of the screen, and its icon next to the clock (you may need to click the `^` arrow to see it).
3. Click the icon, or right-click the pet, to open the menu:

| Menu item | What it does |
| --- | --- |
| Take a break now | Starts a 20-second break |
| Eye break every 20 minutes | Turns the eye break on or off |
| My reminders... | Add, edit, delete, or turn your own reminders on and off |
| Choose your pet | Puppy, Cat, Bunny, Panda or Surprise me |
| Show pet on desktop | Shows or hides the desktop pet |
| Pause for 1 hour / Resume | No breaks or reminders for an hour |
| Start with Windows | Off by default |
| Exit | Closes the app |

Press **Esc** or click to skip a break.

Windows SmartScreen may warn you the first time, because the file is not signed.

### Playing with your pet

| You do this | The pet does this |
| --- | --- |
| Rest the mouse on it | Wakes up, waves, and watches your mouse |
| Click it | Shows love, giggles or cheers, and tells you when the next break is |
| Stroke it with the mouse | Shows love |
| Drag it | Goes where you put it, and remembers the place |
| Leave it alone | Yawns and falls asleep after a few seconds |

It hides while a full-screen app is open.

### Your own reminders

![Adding a reminder](docs/add-window.png)

- **When:** every 1 to 1440 minutes, or at a set time on the days you choose.
- **Show as:** a speech bubble from your desktop pet, or full screen for 5 to 300 seconds.
- The speech bubble has two buttons: **Done** and **In 5 minutes**. It closes by itself after 20 seconds. If the desktop pet is hidden, a small card appears in the corner for 8 seconds instead.
- **Message:** up to 80 characters, in any language. Emoji are shown in one colour.
- A set-time reminder you missed while away is shown when you return, if it is less than an hour late. Reminders missed during a pause are skipped.

Your settings are in `%APPDATA%\EyeBreak`. `reminders.txt` is a plain text file. If it gets damaged, EyeBreak keeps every reminder it can read and saves a copy of the original as `reminders.damaged.txt`.

## How to build

1. Install [MSYS2](https://www.msys2.org/), open its **UCRT64** terminal and run:
   `pacman -S mingw-w64-ucrt-x86_64-gcc`
2. In this folder, run `build.bat`. It creates `EyeBreak.exe`.

`EyeBreak.exe /test` starts the first break after 5 seconds.
`build.bat pictures` redraws the pictures in `docs` and the app icon.

## How it works

| File | Job |
| --- | --- |
| `src/eyebreak.c` | Start-up, tray menu, and the one timer that decides what is next |
| `src/companion.c` | The desktop pet: mouse, sleeping, speech bubble |
| `src/overlay.c` | Break screen, corner card, sound |
| `src/reminders.c` | Your reminders: times, file, list and edit windows |
| `src/pets.h` | The pets |
| `src/scenes.h` | What the pets do, and the words that match each scene |
| `src/art.c`, `src/life.h` | Let the other files use the drawings |
| `src/gfx.c`, `src/gfx.h` | Loads the Windows drawing library (GDI+) only while drawing |

The app works out the next moment something is due and sets one Windows timer for it. Until then it sleeps. While a countdown is running it also wakes about once every 5 minutes to check whether you are still there.

To add a pet or a scene, follow the short guide at the top of `src/pets.h` or `src/scenes.h`.

## License

[MIT](LICENSE)
