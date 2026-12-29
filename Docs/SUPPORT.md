# Help with Common Apocalypse Simulator

Found a mistake, or stuck? Write to us [on GitHub](https://github.com/Jellman86/common-apocalypse-simulator/issues). Say which disaster it was, what you had set, and what kind of computer you have.

If the app crashed or ran slowly, its log helps. Click **About and credits** on the first screen, then **Show the log**. Attach `Simulator.log`, and `Simulator, last time.log` if the app closed by itself. They say how fast it ran and what it was working on, not where you are. The app never sends them anywhere.

The [guide](GUIDE.md) explains every screen. [How it compares with real events](EVIDENCE.md) says how far to trust the numbers.

## What it needs

- A Mac with an Apple chip (M1 or newer) and macOS 14 or later, or a PC with 64-bit Windows 10 or later and a graphics card made for games. [How fast it runs](SPEED.md)
- The internet only for satellite pictures and streets. Without it, the map is less sharp and the town around you is invented.

## What people run into

**A large asteroid takes minutes to work out.** From 10 km on, the app simulates how the rock of the Earth flows. **Stop here** plays what there is so far. If only the tsunami is missing, **Start now** plays while the rest is worked out. To never wait, untick **Work everything out before it starts** in the settings on the first screen.

**It stutters, or the computer gets warm.** Choose **Save power** in the settings. The numbers stay the same.

**There are no satellite pictures or streets.** See whether **Load satellite pictures and streets** is ticked under **About and credits**. They come from two free services that are sometimes down. The app looks for them again as you move around.

**Where are the files I saved?** Click **Saved. Show the folder**. Look at them before you share them: they say which place you had chosen.

## Remove everything it keeps

First quit the app and delete it. Then delete these folders:

| Where you got it | Folders |
|---|---|
| Mac App Store | `~/Library/Containers/io.github.jellman86.CommonApocalypseSimulator` |
| Downloaded for a Mac | `~/Library/Application Support/Epic/Impactor` and `~/Library/Logs/Impactor` |
| Windows | `%LOCALAPPDATA%\Impactor` |

On a Mac, choose **Go > Go to Folder** in the Finder and paste the name. What you saved yourself is in a folder called Common Apocalypse Simulator in your Documents. In the version from the Mac App Store that folder is inside the first one above, so it goes with it.
