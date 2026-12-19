# Easy PNGTuber

OBS Studio 33 source plugin that displays a PNGTuber avatar built from folders of image frames.

## Usage

Add an **Easy PNGTuber** source, then in its properties choose:

- **Base Avatar**: folder of frames for the base animation, and its FPS.
- **Blink Animation**: folder of frames played at a random interval between the minimum and maximum (milliseconds).

Frames are played in natural filename order (`frame2` before `frame10`). Supported formats: png, jpg, bmp, tga, webp.

## Building

Follows the [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) workflow:

```
cmake --preset windows-x64
cmake --build --preset windows-x64
```

## License

GPL-2.0-only. See `LICENSE`.
