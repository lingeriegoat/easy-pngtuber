# Easy PNGTuber

An easy to use plugin for OBS to allow you to add an animated PNG avatar to your streams. Runs entirely inside OBS, no outside dependencies are required except the art for your avatar.

## Installation

Download the latest release from the [Releases](https://github.com/lingeriegoat/easy-pngtuber/releases) page. Unzip the contents into your OBS plugins folder, usually located in `C:\ProgramData\obs-studio\plugins`.

If you are using a portable version of OBS, your plugins folder should be in the root of your OBS directory, if not, create it, ie (`C:\OBSPortable\plugins`) and then unzip the `easy-pngtuber` folder into there.

## Usage

Add an **Easy PNGTuber** source, then in its properties choose:

- **Base Avatar**: folder of frames for the base animation, and its FPS.
- **Additional Animations**: You can select folders containing additional animation frames, such as for blinking, idle, and talking

Also has support for different animations depending on the volume of your voice, with thresholds able to be set for each of the 3 levels (normal, loud, and yelling)

Frames are played in natural filename order (`frame2` before `frame10`). Supports png, jpg, bmp, tga, and webp.

Also has additional built in animations for motion of the avatar during talking, such as "up and down", sway, pulse, and more, to liven up your png.

## Building

Follows the [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) workflow:

```
cmake --preset windows-x64
cmake --build --preset windows-x64
```

## License

GPL-2.0. See `LICENSE`.
