If you like my plugin, please check out my stream on twitch!

https://www.twitch.tv/lingeriegoat

[<img width="600" height="225" alt="image" src="https://github.com/user-attachments/assets/a7cb5155-84c2-467d-8ad1-d9e2e48af65d" />](https://www.twitch.tv/lingeriegoat)

A little support goes a long way! If you’d like to help me keep creating, you can do so at https://ko-fi.com/lingeriegoat

[<img width="320" height="416" alt="image" src="https://github.com/user-attachments/assets/7eb87197-aa50-41a4-8543-b74e7c938a21" />](https://ko-fi.com/lingeriegoat)

Please note that donations are entirely optional, if you want new features in the plugin or just want to ask questions, please do not donate just for that reason. You can ask questions here, on the OBS forums, or on my twitch stream when I am live.

Need additional help? You can try visiting the discord server!

[<img width="320" height="340" alt="discord icon" src="https://github.com/user-attachments/assets/c5bf0624-fcca-4226-89f1-bbf791a7d6be" />](https://discord.gg/HgZ2XA9B2u)


# Easy PNGTuber

An easy to use plugin for OBS to allow you to add an animated PNG avatar to your streams. Runs entirely inside OBS, no outside dependencies are required except the art for your avatar.

<img width="1063" height="1901" alt="image" src="https://github.com/user-attachments/assets/95fe81fa-3f17-4a74-a618-487d50ce5fb1" />


# Features

- Optional Discord mode that reacts to someone speaking in your voice channel
- Supports both single images for each pose, or a set of images that form an animation
- Multiple "talking" animation styles
- Loudness-aware settings, allowing you to choose different frames or animations based on your sound source peaks (ie, switch to an angry or excited avatar when youre screaming)
- Customize the frame rate of each animation set
- Supports "hidden" interactions with the idle setting (did the png just wink???)
- Import/export your settings, so moving computers is easy

Animation Examples:

Pulse

<img width="400" height="349" alt="pulse animation" src="https://github.com/user-attachments/assets/ab1ff189-3a63-439c-8b1b-8fb3cb201aeb" />

Squash and Stretch

<img width="400" height="345" alt="squash and stretch animation" src="https://github.com/user-attachments/assets/98d08a84-36b9-4976-b7ed-007d32e97616" />

Sway

<img width="400" height="345" alt="sway animation" src="https://github.com/user-attachments/assets/4f656a1e-4654-4476-b85d-4e6bbded370d" />

Up and Down

<img width="400" height="345" alt="up and down animation" src="https://github.com/user-attachments/assets/33ad4dba-1cbf-429a-aaac-5bc489fb057a" />

Transition Between Talking and Yelling

<img width="400" height="354" alt="yell animation 3" src="https://github.com/user-attachments/assets/d61e03f1-de56-499d-b65a-ac2860c82e58" />


# Installation

Download the latest release from the [Releases](https://github.com/lingeriegoat/easy-pngtuber/releases) page. Unzip the contents into your OBS plugins folder, usually located in `C:\ProgramData\obs-studio\plugins`.

If you are using a portable version of OBS, your plugins folder should be in the root of your OBS directory, if not, create it, ie (`C:\OBSPortable\plugins`) and then unzip the `easy-pngtuber` folder into there.

# Usage

Add an **Easy PNGTuber** source, then configure its settings.

Each animation state expects a folder, so its easiest to lay out your folders in an order such as this:

<img width="538" height="139" alt="image" src="https://github.com/user-attachments/assets/afc73bc7-68c3-4d9d-9901-324075fad051" />

If you have a very low frame rate animation, its best to only use 1 or 2 frames for each action, ie, 1 frame for blink, 2 frames for "Talking" to simulate the mouth flap, etc.

For example, these are my animation sets:

Base:

<img width="139" height="144" alt="image" src="https://github.com/user-attachments/assets/327a5eb3-9418-43e6-81b0-2587b357c679" />

Blink:

<img width="122" height="130" alt="image" src="https://github.com/user-attachments/assets/f3616a6b-0371-400b-97c2-5d10733209c1" />

Talking:

<img width="252" height="136" alt="image" src="https://github.com/user-attachments/assets/cc9ae66f-60f4-413d-8f16-75156da70943" />

Talking Blink:

<img width="234" height="142" alt="image" src="https://github.com/user-attachments/assets/a6ede8ab-fc73-40d5-b5d0-808c85dab691" />

Despite being very few frames, these animations look nice on stream and flow into each other very nicely as well. Note that some are duplicated across poses to give a cleaner look during animation.

You do not need to choose animations for each possible pose. You can leave them blank and they will be skipped. 

The "Avatar Animation (Yelling)" setting can still be applied to your base "talking" animation if no "Yelling" animation frames are selected.

Frames are played in alphabetical order. For ease of use, I recommend naming each frame as `01.png`, `02.png`, etc, or similar.

Also has additional built in animations for motion of the avatar during talking, such as "up and down", sway, pulse, and more, to liven up your png.

## Discord mode

Rather than tracking an OBS audio source, enabling this option will animate the avatar when a selected user in your discord voice call speaks. You can use this to set up avatars for your friends on your stream. Just add 1 new source of this plugin for each friend you want to have represented on your stream.

To use this option, you will need to create a discord application and provide the client ID and secret to the plugin. You only have to do this one time, all instances of the plugin will share the same ID and secret.

This feature ***only*** supports the discord desktop client. The web client is not, and can not, be supported as it does not provide an RPC server.

To set up this feature, please follow these steps:

1. Open https://discord.com/developers/applications while logged in to the same account as your Discord desktop app, and click **New Application**.
2. Name your application. You can leave all other fields in **General Information** blank.
3. Click **OAuth2** from the menu on the left hand side, scroll to the bottom of the page and add `http://localhost` under **Redirects**, and click **save**.
4. Copy the **Client ID**, then click **Reset Secret** and copy the **Client Secret**. Never show the secret on stream or share it.
5. Back in the plugin, open the settings and select **Use Alternate Discord Mode?**, then paste both the client ID and the secret, then click **Authorize**.
6. Accept the prompt in Discord.
7. Join a voice channel and pick the **Tracked User**.

Your client ID and secret are saved to your plugin config, stored securely (encrypted by your Windows account, or in the macOS Keychain or Linux keyring) and shared by all Easy PNGTuber sources. This is NOT the same thing as your discord login, it is only the client ID and secret of the app you created in step 1.

### Linux

- A keyring such as GNOME Keyring or KWallet must be available, otherwise you need to authorize again each time OBS starts.
- If OBS is installed as a Flatpak, run `flatpak override --user --filesystem=xdg-run/discord-ipc-0 com.obsproject.Studio` and restart OBS.

# Troubleshooting

## When I change the Animation Strength setting, my avatar moves!

This is unfortunately unavoidable, because the different strengths can shake the image outside of the bounding box, so we have to increase the bounding box as the strength of the animation "shakes" increase. One solution is to right click your `Easy PNGTuber` source and select "Edit Transform", and then choose Center alignment, this will grow the bounding box from the center out, and will not shift your avatar around as much (it still may shift a little depending on if your avatar is offcenter in the bounding box or not)

<img width="879" height="261" alt="image" src="https://github.com/user-attachments/assets/b6463e4e-8ba5-4216-bc9f-4e0575a81573" />

Make sure that the whole bounding box is still within the canvas borders after changing the strength though, or your avatar may clip off the screen. If you want that though, its totally fine as well.

## I installed the plugin properly but i dont see Easy PNGTuber as a source?

Most likely Windows Defender has "blocked" the easy-pngtuber.dll file. You can unblock this by going to the installation directory, probably something like `C:\ProgramData\obs-studio\plugins\easy-pngtuber`, right clicking the `easy-pngtuber.dll` file, selecting `Properties`, and then clicking `Unblock`, and then `Apply`. Then close OBS and reopen it, and the plugin should work.

This is an example of what the "Unblock" option looks like:

<img width="361" height="506" alt="image" src="https://github.com/user-attachments/assets/c5a79132-ae74-483f-a440-7d6f8f754401" />

If you dont see the DLL there at all, then microsoft defender or some other anti-virus has likely removed it. Look up instructions for your particular anti-virus on how to resolve this, or extract another copy of it from the zip file, paste it in this folder manually, watch for any messages from your anti-virus, then follow its instructions to have it ignore this file.

## None of this helps me!

Please create an issue here on github or a post on the OBS forums thread (https://obsproject.com/forum/threads/native-nowplaying-widget-for-obs.196014/) describing the problem with as much detail as possible, I will try to help you. Or, you can join the discord server to ask questions as well: https://discord.gg/HgZ2XA9B2u


# Building

Follows the [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) workflow:

```
cmake --preset windows-x64
cmake --build --preset windows-x64
```

# License

All code licensed under GPL-2.0. See `LICENSE`.

Slime Avatars from [Pixelsnorf's Free Platformer Slimes](https://pixelsnorf.itch.io/platformer-slimes) [© 2023-2026,CC BY 4.0](https://creativecommons.org/licenses/by/4.0/deed.en)

Slime Avatars have been recolored and resized. 
