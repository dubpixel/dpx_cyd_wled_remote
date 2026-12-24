<!-- Improved compatibility of back to top link: See: https://github.com/othneildrew/Best-README-Template/pull/73 -->
<a id="readme-top"></a>

<!--  *** Thanks for checking out the Best-README-Template. If you have a suggestion that would make this better, please fork the repo and create a pull request or simply open an issue with the tag "enhancement". Don't forget to give the project a star! Thanks again! Now go create something AMAZING! :D -->



<!-- /// d   u   b   p   i   x   e   l  ---  f   o   r   k   ////--v0.5.7 -->
<!--this has additionally been modifed by @dubpixel for hardware use -->
<!--search dpx_cyd_wled_remote.. search & replace is COMMAND OPTION F -->

<!--this is the version for software -->
<!--todo ** add small product image thats not in a details tag -->
<!--todo ** new software product image? Remove it? -->
<!--igure out how to get the details tag to properly render in jekyll for gihub pages.-->



<!-- PROJECT SHIELDS -->
<!-- *** I'm using markdown "reference style" links for readability. Reference links are enclosed in brackets [ ] instead of parentheses ( ). See the bottom of this document for the declaration of the reference variables for contributors-url, forks-url, etc. This is an optional, concise syntax you may use. https://www.markdownguide.org/basic-syntax/#reference-style-links -->
<div align="center">

[![Contributors][contributors-shield]][contributors-url]
[![Forks][forks-shield]][forks-url]
[![Stargazers][stars-shield]][stars-url]
[![Issues][issues-shield]][issues-url]
[![License][license-shield]][license-url]
[![LinkedIn][linkedin-shield]][linkedin-url]
</div>
<!-- PROJECT LOGO -->
<div align="center">
  <a href="https://github.com/dubpixel/dpx_cyd_wled_remote">
    <img src="images/logo.png" alt="Logo" height="120">
  </a>
<h1 align="center">dpx_cyd_wled_remote</h1>
<h3 align="center"><i>a sassy project tag line here</i></h3>
  <p align="center">
    A touch remote for WLED lights on a ~$10 ESP32 "Cheap Yellow Display"
    <br />
     »  
     <a href="https://github.com/dubpixel/dpx_cyd_wled_remote"><strong>Project Here!</strong></a>
     »  
     <br />
    <a href="https://github.com/dubpixel/dpx_cyd_wled_remote/issues/new?labels=bug&template=bug-report---.md">Report Bug</a>
    ·
    <a href="https://github.com/dubpixel/dpx_cyd_wled_remote/issues/new?labels=enhancement&template=feature-request---.md">Request Feature</a>
    </p>
</div>
   <br />
<!-- TABLE OF CONTENTS -->
<details>
  <summary><h3>Table of Contents</h3></summary>
<ol>
    <li>
      <a href="#about-the-project">About The Project</a>
      <ul>
        <li><a href="#built-with">Built With</a></li>
      </ul>
    </li>
    <li>
      <a href="#getting-started">Getting Started</a>
      <ul>
        <li><a href="#prerequisites">Prerequisites</a></li>
        <li><a href="#installation">Installation</a></li>
      </ul>
    </li>
    <li><a href="#usage">Usage</a></li>    
    <li><a href="#roadmap">Roadmap</a></li>
    <li><a href="#contributing">Contributing</a></li>
    <li><a href="#license">License</a></li>
    <li><a href="#contact">Contact</a></li>
    <li><a href="#acknowledgments">Acknowledgments</a></li>
</ol>
</details>
<!-- ABOUT THE PROJECT -->
<details>
<summary><h3>About The Project</h3></summary>

A touch remote for [WLED](https://kno.wled.ge) lights that runs on the Sunton ESP32-2432S028R
("Cheap Yellow Display"). The screen shows what the LEDs are doing, live. The interface takes
its accent colour from the light, the brightness slider is filled with the real pixels, and
when you leave it alone it turns into an ambient glow.

- Finds WLED lights by itself (mDNS, WLED's own broadcast, and the lights those know about). You can also add one by IP.
- Power, brightness, colour wheel, three colour slots, white and warmth sliders on lights that have them.
- All effects with their own named sliders, all palettes drawn as they look, presets and playlists.
- Segments: control all of them or one at a time. Matrix lights show as a matrix.
- Swipe the light on the home tab for the next preset. The moon starts a 60 minute fade.
- All on / all off across every light.
- Stays in step when someone changes the light from the app or another remote.
- The RGB LED on the back glows with the light. Optional tap sound, dimming in the dark, flipped screen.

Written against the WLED 0.15.3 source.
</br>

*author(s): // www.dubpixel.tv  - i@dubpixel.tv | other authors* 
</br>
<h3>Images</h3>

![Every screen, captured from the simulator][product-front]

Captured from the simulator, not photos of a device.
</details>
<p align="right">(<a href="#readme-top">back to top</a>)</p>

### Built With

 * PlatformIO + Arduino (ESP32)
 * [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI)
 * [XPT2046_Touchscreen](https://github.com/PaulStoffregen/XPT2046_Touchscreen)
 * [DPX_CYD_FRM_TEMPLATE](https://github.com/dubpixel/DPX_CYD_FRM_TEMPLATE)

<!--
 * [![KiCad][KiCad.org]][KiCad-url]
 * [![Fusion360][Fusion-360]][Autodesk-url]
 * [![FastLed][FastLed.io]][FastLed-url]
 * [![Fusion360][Fusion-360]][Autodesk-url]
 * [![Next][Next.js]][Next-url]
 * [![React][React.js]][React-url]
 * [![Vue][Vue.js]][Vue-url]
 * [![Angular][Angular.io]][Angular-url]
 * [![Svelte][Svelte.dev]][Svelte-url]
 * [![Laravel][Laravel.com]][Laravel-url]
 * [![Bootstrap][Bootstrap.com]][Bootstrap-url]
 * [![JQuery][JQuery.com]][JQuery-url]
 
-->
<p align="right">(<a href="#readme-top">back to top</a>)</p>
<!-- GETTING STARTED -->

## Getting Started

### Prerequisites

* A Sunton ESP32-2432S028R (CYD) and a USB cable that carries data
* At least one light running WLED, on 2.4 GHz Wi-Fi the CYD can join
* [PlatformIO](https://platformio.org)

### Installation

Boards with the same part number ship with different display chips, and some with a
different backlight pin. Start with `cyd_st7789`.

| What you see | Use |
|---|---|
| Clean picture | `cyd_st7789` was right |
| A band of static on the right or bottom edge | `cyd_ili9341` |
| Nothing, or a dark screen | `cyd_st7789_bl27`, then `cyd_ili9341_bl27` |

From source, with [PlatformIO](https://platformio.org):

```bash
pio run -e cyd_st7789 --target upload
```

From a prebuilt file, with `pip install esptool` (this erases saved settings):

```bash
esptool.py --chip esp32 --baud 460800 write_flash 0x0 dist/dpx_cyd_wled_remote-cyd_st7789-*.bin
```

On first start, pick your Wi-Fi (2.4 GHz) and type the password. If there is one light it
connects straight away, otherwise you choose from a list. If taps land in the wrong
place, use Settings > Calibrate touch.

<p align="right">(<a href="#readme-top">back to top</a>)</p>

<!-- USAGE EXAMPLES -->
## Usage

The tabs along the bottom are Light, Color, Effects, Palettes and Presets. Tap the light's
name at the top left to switch lights, turn everything on or off, or open Settings.

### Drive it over USB

The board answers simple commands on its USB serial port, so a script (or Claude) can
see the screen and press it. The simulator answers the same commands.

```bash
pip install pillow pyserial
```

```bash
python3 tools/cyd.py --port auto state shot:now.png tap:96,218 wait:0.5 shot:color.png
```

`shot` re-renders the screen from the firmware's state. It shows what the firmware
thinks it drew, so it cannot reveal a wrong display driver. That needs eyes or a camera.

### Try it without a board

```bash
make -C sim
```

```bash
python3 test_e2e/run.py
```

The tests need Linux, root, Pillow and `ip`. They run the real UI and network code
against fake WLED lights. See `AGENTS.md` for how the pieces fit together.

### What has and has not been tested

| Checked | How |
|---|---|
| UI, WLED protocol, reconnects, setup | 15 scripted end to end tests against fake lights, also under ASan + UBSan |
| Parser and drawing | 71 unit checks, including 60,000 rounds of corrupted input |
| The ESP32 firmware boots, draws and responds | Espressif's QEMU, with the radio compiled out |
| All four board variants | They compile |

**Not tested yet:** a real CYD, real touch, real Wi-Fi, real WLED.

<!-- ROADMAP -->
## Roadmap

- [ ] Run it on a real CYD with a real WLED light
- [ ] Speaker test / sound playback mode, borrowed from `dpx_cyd_spkrtestr` (under discussion)

See the [open issues](https://github.com/dubpixel/dpx_cyd_wled_remote/issues) for a full list of proposed features (and known issues).

<!-- CONTRIBUTING -->
## Contributing

_Contributions are what make the open source community such an amazing place to learn, inspire, and create. Any contributions you make are **greatly appreciated**._

If you have a suggestion that would make this better, please fork the repo and create a pull request. You can also simply open an issue with the tag "enhancement".
Don't forget to give the project a star! Thanks again!

1. Fork the Project
2. Create your Feature Branch (`git checkout -b feature/AmazingFeature`)
3. Commit your Changes (`git commit -m 'Add some AmazingFeature'`)
4. Push to the Branch (`git push origin feature/AmazingFeature`)
5. Open a Pull Request

### Top contributors:
<a href="https://github.com/dubpixel/dpx_cyd_wled_remote/graphs/contributors">
  <img src="https://contrib.rocks/image?repo=dubpixel/dpx_cyd_wled_remote" alt="contrib.rocks image" />
</a>

<!-- LICENSE -->
## License
Distributed under the Unlicense. See `LICENSE.txt` for more information, and `THIRD_PARTY.md`
for the font and the WLED test data, which keep their own licences.
<!-- CONTACT -->
## Contact

  ### Joshua Fleitell - i@dubpixel.tv

  Project Link: [https://github.com/dubpixel/dpx_cyd_wled_remote](https://github.com/dubpixel/dpx_cyd_wled_remote)

<!-- ACKNOWLEDGMENTS -->
## Acknowledgments

  * [WLED](https://github.com/wled/WLED) - the lights this is a remote for
  * [Barlow](https://github.com/jpt/barlow) - the typeface

<p align="right">(<a href="#readme-top">back to top</a>)</p>

<!-- MARKDOWN LINKS & IMAGES -->
<!-- https://www.markdownguide.org/basic-syntax/#reference-style-links -->
[contributors-shield]: https://img.shields.io/github/contributors/dubpixel/dpx_cyd_wled_remote.svg?style=flat-square
[contributors-url]: https://github.com/dubpixel/dpx_cyd_wled_remote/graphs/contributors
[forks-shield]: https://img.shields.io/github/forks/dubpixel/dpx_cyd_wled_remote.svg?style=flat-square
[forks-url]: https://github.com/dubpixel/dpx_cyd_wled_remote/network/members
[stars-shield]: https://img.shields.io/github/stars/dubpixel/dpx_cyd_wled_remote.svg?style=flat-square
[stars-url]: https://github.com/dubpixel/dpx_cyd_wled_remote/stargazers
[issues-shield]: https://img.shields.io/github/issues/dubpixel/dpx_cyd_wled_remote.svg?style=flat-square
[issues-url]: https://github.com/dubpixel/dpx_cyd_wled_remote/issues
[license-shield]: https://img.shields.io/github/license/dubpixel/dpx_cyd_wled_remote.svg?style=flat-square
[license-url]: https://github.com/dubpixel/dpx_cyd_wled_remote/blob/main/LICENSE.txt
[linkedin-shield]: https://img.shields.io/badge/-LinkedIn-black.svg?style=flat-square&logo=linkedin&colorB=555
[linkedin-url]: https://linkedin.com/in/jfleitell
[product-front]: images/ui.png
[product-rear]: images/rear.png
[product-front-rendering]: images/front_render.png
[product-rear-rendering]: images/rear_render.png
[product-pcbFront]: images/pcb_front.png
[product-pcbRear]: images/pcb_rear.png
[Next.js]: https://img.shields.io/badge/next.js-000000?style=for-the-badge&logo=nextdotjs&logoColor=white
[Next-url]: https://nextjs.org/
[React.js]: https://img.shields.io/badge/React-20232A?style=for-the-badge&logo=react&logoColor=61DAFB
[React-url]: https://reactjs.org/
[Vue.js]: https://img.shields.io/badge/Vue.js-35495E?style=for-the-badge&logo=vuedotjs&logoColor=4FC08D
[Vue-url]: https://vuejs.org/
[Angular.io]: https://img.shields.io/badge/Angular-DD0031?style=for-the-badge&logo=angular&logoColor=white
[Angular-url]: https://angular.io/
[Svelte.dev]: https://img.shields.io/badge/Svelte-4A4A55?style=for-the-badge&logo=svelte&logoColor=FF3E00
[Svelte-url]: https://svelte.dev/
[Laravel.com]: https://img.shields.io/badge/Laravel-FF2D20?style=for-the-badge&logo=laravel&logoColor=white
[Laravel-url]: https://laravel.com
[Bootstrap.com]: https://img.shields.io/badge/Bootstrap-563D7C?style=for-the-badge&logo=bootstrap&logoColor=white
[Bootstrap-url]: https://getbootstrap.com
[JQuery.com]: https://img.shields.io/badge/jQuery-0769AD?style=for-the-badge&logo=jquery&logoColor=white
[JQuery-url]: https://jquery.com 
[KiCad.org]: https://img.shields.io/badge/KiCad-v8.0.6-blue
[KiCad-url]: https://kicad.org 
[Fusion-360]: https://img.shields.io/badge/Fusion360-v4.2.0-green
[Autodesk-url]: https://autodesk.com 
[FastLed.io]: https://img.shields.io/badge/FastLED-v3.9.9-red
[FastLed-url]: https://fastled.io 
