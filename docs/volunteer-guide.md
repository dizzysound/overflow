# Volunteer guide: set up Overflow in 10 minutes

Overflow sends the picture and sound from OBS to TVs in other rooms. It uses AirPlay, so you need
no extra cables. This guide is for the person who sets it up for the first time, and for the
person who runs it on Sunday morning.

You need:

- A computer that runs OBS Studio 32 (Windows 10 or 11, macOS 13 or later, or Linux).
- One or more TVs or boxes that accept AirPlay (for example an Apple TV or a Roku TV).
- The computer and the TVs on the same network.
- Someone at each TV the first time, to read a code from the screen.

Do the first setup outside service time.

## 1. Install (about 3 minutes)

Download the file for your system from the [Releases](../../../releases) page, then **close OBS**.

**Windows**

If the release has a file that ends in `-setup.exe`, run it. It does steps 1 to 4 for you. It is not
code-signed, so if Windows says "Windows protected your PC", click **More info**, then **Run anyway**.
If the release has only the zip file, do these steps:

1. Right-click the `obs-overflow-<version>-windows-x64.zip` file and choose **Extract All...**.
2. Open the folder `C:\ProgramData\obs-studio\plugins\`. The `ProgramData` folder is hidden. Type
   the path in the address bar of File Explorer. If the `plugins` folder does not exist, create it
   first (in `C:\ProgramData\obs-studio\`, make a new folder named `plugins`).
3. Put the `obs-overflow` folder from the zip into `plugins`. Check that this file exists:
   `C:\ProgramData\obs-studio\plugins\obs-overflow\bin\64bit\obs-overflow.dll`.
   If the file is one folder deeper, move the folder up one level. OBS does not load the plug-in from
   the wrong place.
4. If Windows Firewall is on, allow `overflow-helper.exe` on private networks when Windows asks.
   If Windows does not ask, the TV can show in the dock but sound and timing do not work. In that
   case, add an inbound rule that allows `overflow-helper.exe` on UDP ports 60000-60099 for private
   networks (see the Network section of [`plugin/README.md`](../plugin/README.md)).

**macOS**

1. Open `obs-overflow-<version>-macos-universal.pkg`.
2. The first time, macOS can block it. Open **System Settings > Privacy & Security** and click
   **Open Anyway**.
3. When OBS first starts, macOS may ask if OBS can find devices on your local network. Click
   **Allow**. If you click Don't Allow, no TV is found.

**Linux**

1. Make the plugins folder if it does not exist: `mkdir -p ~/.config/obs-studio/plugins`.
   Extract `obs-overflow-<version>-linux-x86_64.tar.gz` into it. For the OBS Flatpak, use
   `~/.var/app/com.obsproject.Studio/config/obs-studio/plugins/` (make it the same way).
2. If a firewall is on (ufw or firewalld), allow UDP ports 60000-60099 from the network of the TVs.

Start OBS. Open **Docks > Overflow**. The Overflow dock appears.

![The Overflow dock in OBS](images/dock.png)

Portable OBS, upgrades and other special cases are in [`plugin/README.md`](../plugin/README.md).

## 2. Find and pair a TV (about 3 minutes)

1. Wake the TV. Make sure it is on the same network as the computer.
2. The TV appears in the dock list in a few seconds. If it does not, see "TV not found" below.
3. Tick the box next to the TV.
4. Click **Start**.
5. The first time, a code shows on the TV. A box titled **AirPlay PIN** opens on the computer. Type
   the code from the TV screen and click OK.
6. The light next to the TV changes: yellow is connecting, green is live, red is stopped.
   Overflow remembers the pairing. You do not type the code again.

If the TV uses an AirPlay password, a box titled **AirPlay password** opens. Type it. You can tick
**Remember this password on this computer**.

To add a TV that is not found, click **Add display...** and type its name and address. Ask the
person who runs your network for the address.

## 3. Name the room and set the delay (about 2 minutes)

Click the gear at the end of the TV's line, or select the TV and click **Display settings...**.

![Display settings](images/display-settings.png)

- **Name**: a short name for the TV, for example "Front TV".
- **Location**: the room, for example "Meeting Room". TVs with the same location are grouped in the
  dock. Tick the box of a room to select all of its TVs.
- **Reconnect automatically after a drop**: leave it on.
- **Send audio to this display**: turn it off for a TV that must show only the picture.

Click **Advanced** at the bottom of the box to open more items. You do not need them at first:

- **Sound and picture delay**: leave it on **Automatic (recommended)**. Overflow uses the delay of
  OBS audio and video and the AirPlay timing of the TV to keep sound and picture together on that
  TV. It does not hear the room. If the TV is in step with itself but not with a separate room
  speaker system, set a fixed delay here by hand.
- **This TV is on Wi-Fi (ride out short dropouts)**: turn it on only for a TV that is on Wi-Fi and
  not on a cable.
- **TV address (only if it is not found)**, **TV port**, **Automatic delay style** and **Sound
  format**: leave them as they are.

Click OK. A change to the delay, the address, the sound or the Wi-Fi option reconnects that TV one
time.

## 4. Start (about 1 minute)

1. Tick the TVs you want.
2. Click **Start**. Click **Stop** when the service ends.

To make Overflow start by itself, click **Settings...** in the dock.

![Overflow settings](images/settings.png)

Under **Start the displays automatically**, tick **With streaming (and stop when streaming
stops)**, or **When OBS starts**. Leave the other settings as they are. The settings under
**Advanced** are for problems only.

Do not change the canvas size or frame rate in OBS while Overflow runs. Click **Stop** first.

---

# Sunday morning checklist

Print this page. Do the checks in order.

## Before service (15 minutes early)

- [ ] Turn on all TVs. Wait until each one shows its home screen.
- [ ] Open OBS. Open **Docks > Overflow**.
- [ ] Each TV is in the list. Tick the TVs you need.
- [ ] Click **Start**. Wait for a green light on every TV you ticked.
- [ ] Look at each TV: a picture is on the screen.
- [ ] Listen at each TV: you hear sound, and it matches the lips of the speaker.
- [ ] If all is good, leave Overflow on. Do not change settings during service.

## When something is wrong

### TV not found

- [ ] Is the TV on and awake? Wake it with its remote.
- [ ] Is the TV on the same network as the computer? A guest network or another Wi-Fi name is a
      different network.
- [ ] macOS only: in **System Settings > Privacy & Security**, find **Local Network** and allow OBS.
- [ ] Windows or Linux: check that the firewall allows `overflow-helper` (see the install step).
- [ ] Restart OBS.
- [ ] Still no TV: click **Add display...** and type the TV address. Ask your network person.

### No audio

- [ ] Is the TV volume up and not muted? Overflow does not change the TV volume unless you turn on
      **Set the receiver volume when connecting**.
- [ ] Open the settings of that TV. Is **Send audio to this display** on?
- [ ] Does the dock say **no audio** for the TV? Open **Settings...**, open **Advanced**, and tick
      **Support TVs that only accept small-format (AAC-ELD) sound**.
- [ ] Does OBS play sound at all? Check the OBS audio meters. The audio track in Overflow **Settings**
      must match the track that holds your sound.
- [ ] Click the TV with the right mouse button and choose **Restart**.

### Sound and picture out of sync

- [ ] Is the TV in step with itself (its own sound and picture agree) but not with the room
      speakers? **Automatic (recommended)** cannot hear the room. Set a fixed **Sound and picture
      delay** for that TV by hand. Keep it, and skip the next step.
- [ ] Are the TV's own sound and picture out of step? Open the settings of that TV and click
      **Advanced**. Set **Sound and picture delay** back to **Automatic (recommended)**.
- [ ] Is the TV on Wi-Fi? In the same **Advanced** area, turn on **This TV is on Wi-Fi (ride out short dropouts)**. A cable is better.
- [ ] Click the TV with the right mouse button and choose **Reconnect**.
- [ ] Still wrong: open **Settings...**, open **Advanced**, and set **Clock matching** to **Simple
      clock for every TV (try if sound drifts)**. Overflow's background program restarts.

### PIN asked again

- [ ] Type the code that shows on the TV. Overflow saves it again.
- [ ] If it says the code was not accepted, read the new code from the TV and type it again.
- [ ] Why it happens: the TV was reset, someone chose **Forget pairing...**, OBS runs with a
      different profile, or Overflow was upgraded from an older version. Someone must be at the TV
      to read the code.

### TV blank (no picture)

- [ ] Is the TV on the right input? Choose AirPlay or the home screen.
- [ ] A TV that woke from standby can have sound but no picture. Click the TV with the right mouse
      button and choose **Restart**.
- [ ] Is the TV on a scene that you excluded? The dock says "off on this scene". It comes back when
      you change to another scene.
- [ ] Is the light red? Point at it with the mouse. The reason shows.
- [ ] Turn the TV off and on. Then **Restart** in Overflow.

## If nothing helps

1. Click **Settings...** in the dock, then **Save diagnostic log...**. Save the file.
2. Send the file to the person who supports your setup. The file hides passwords and codes.
3. Use another way to show the service in that room until the problem is fixed.
