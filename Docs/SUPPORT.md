# Help with Common Apocalypse Simulator

Found a mistake, or stuck? Write to us [on GitHub](https://github.com/Jellman86/common-apocalypse-simulator/issues). Say which disaster it was, what you had set, and what kind of computer you have.

If the app crashed or ran slowly, its log helps. Click **About and credits** on the first screen, then **Show the log**, and attach `Simulator.log` (plus `Simulator, last time.log` if it quit on its own). Logs record how fast the app ran and what it was working on, never your location, and the app never sends them anywhere.

The [guide](GUIDE.md) explains every screen. [How it compares with real events](EVIDENCE.md) says how far to trust the numbers.

## What it needs

- A Mac with an Apple chip (M1 or newer) and macOS 14 or later, or a PC with 64-bit Windows 10 or later and a graphics card made for games. [How fast it runs](SPEED.md)
- The internet only for satellite pictures, hills and streets. Offline, the map is less sharp, the land is level and your town is invented.

## What people run into

**A large asteroid takes minutes to work out.** The ready-made events are ready within seconds, because their results come with the app. Your own are worked out the first time you play them. From 10 km wide, the app simulates how the rock of the Earth flows. **Stop here and play** shows what is ready so far. If only the tsunami is left, **Start now** plays while the rest is worked out. To skip the wait, untick **Work everything out before it starts** in the settings on the first screen.

**It stutters, or the computer gets warm.** Choose **Save power** in the settings. The numbers stay the same.

**There are no satellite pictures, hills or streets.** Check that **Load satellite pictures, hills and streets** is ticked under **About and credits**. They come from free services that are sometimes down, and the app tries again as you move around.

**Where are the files I saved?** Click **Saved. Show the folder**. Look at them before you share them, because they show which place you had chosen.

## Remove everything it keeps

Quit the app and delete it, then delete these folders:

| Where you got it | Folders |
|---|---|
| Mac App Store | `~/Library/Containers/io.github.jellman86.CommonApocalypseSimulator` |
| Downloaded for a Mac | `~/Library/Application Support/Epic/Impactor`, `~/Library/Logs/Impactor` and `~/Library/Caches/CommonApocalypseSimulator` |
| Windows | `%LOCALAPPDATA%\Impactor` and `%LOCALAPPDATA%\CommonApocalypseSimulator` |

On a Mac, choose **Go > Go to Folder** in the Finder and paste the path. Files you saved yourself are in a folder called Common Apocalypse Simulator in your Documents, or in your Downloads if the app came from the Mac App Store. Delete that folder too if you no longer want them.
