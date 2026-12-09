# AudioBroadcaster

AudioBroadcaster is a real-time live audio broadcasting project built on the ESP32-S31 platform. It captures microphone input, encodes the audio with LC3, and broadcasts it over Bluetooth LE Audio using Auracast. The system is designed for guided tours, lecture audio distribution, conference presentations, museum explanations, and other live audio-sharing scenarios where a single speaker needs to stream audio to many listeners without requiring a physical wired connection.

This project is optimized for portability, low-cost hardware, and simple deployment. It turns an ESP32-S31 development board into a live microphone transmitter that can send audio to compatible Auracast-enabled receivers such as Bluetooth LE Audio headphones or receiving devices.

## Why this project exists

Traditional audio distribution often depends on wired infrastructure, dedicated transmitters, or proprietary wireless systems. AudioBroadcaster explores a more open, scalable approach using Bluetooth LE Audio and Auracast:

- one microphone source
- one live broadcaster
- many nearby receivers can listen
- ideal for tours, speeches, training, exhibitions, and public announcements

## Product positioning

This project can be described as:

- an Auracast live audio broadcaster
- a Bluetooth LE Audio microphone transmitter
- a wireless guided tour audio transmitter
- a speech and presentation broadcast device
- a real-time audio distribution module for ESP32

## Key features

- ESP32-S31 based hardware design
- microphone audio capture from the onboard audio path and codec chain
- real-time audio processing and LC3 encoding
- Auracast broadcast source implementation
- live audio streaming with low-latency transmission
- support for public address, guided narration, and speech distribution scenarios
- configurable device behavior for recording, playback, and broadcasting workflows
- SD card storage support for recordings and local media workflows

## Typical use cases

### Guided tours and sightseeing
A guide speaks into a microphone while visitors receive the audio directly on their Bluetooth headphones. This creates a private, hands-free listening experience without the need for a wired headset system.

### Conference and lectures
A lecturer or presenter can broadcast their voice to audience members using receiving devices. This reduces the need for large public address systems and allows listeners to follow the content in a more personal and comfortable way.

### Museums and exhibitions
The system can be used to deliver narration or commentary to visitors as they move through exhibits or galleries.

### Training and live briefing
AudioBroadcaster can support training sessions, workshop briefings, and live instruction where a single speaker needs to reach multiple listeners in real time.

### Public announcements
It can also serve as a lightweight broadcast transmitter for localized announcements in warehouses, event spaces, and indoor environments.

## Technical overview

The project combines the following building blocks:

- ESP32-S31 microcontroller
- Bluetooth LE Audio / Auracast broadcast source support
- LC3 audio codec for efficient low-bitrate audio transmission
- microphone input and audio capture pipeline
- ES8389 audio codec support
- SD card storage for files and recordings
- real-time scheduler and streaming logic for broadcast transmission

In practice, the firmware captures audio from the microphone, converts it into a suitable digital stream, encodes it with LC3, and pushes it into the Auracast broadcast pipeline for transmission to nearby receivers.

## Search-friendly project keywords

If you want this repository to be easy to find on GitHub, these are useful keywords:

- ESP32 Auracast
- Bluetooth LE Audio
- Auracast broadcaster
- LC3 audio
- microphone transmitter
- wireless guided tour audio
- live audio broadcast
- ESP32 audio transmitter
- BLE audio broadcast
- Bluetooth audio streaming
- speech broadcast device
- museum audio guide
- lecture audio transmitter

## Hardware context

This project is designed around the ESP32-S31 development board and uses audio peripherals and codec components typical of compact embedded audio systems. The implementation includes support for:

- microphone input chain
- I2S audio interface
- ES8389 codec driver
- SD card storage
- LED and board-level control support
- custom UI and recorder logic

## Project structure

- `main/` — application and firmware logic
- `components/` — project components and platform support
- `build/` — generated build artifacts
- `sdkconfig` / `sdkconfig.defaults` — configuration for the ESP-IDF project
- `partitions-16MiB.csv` — flash partition layout

## Build and usage

This project is built with the ESP-IDF toolchain. Typical workflow:

```bash
idf.py set-target esp32s31
idf.py reconfigure
idf.py build
idf.py flash monitor
```

The exact configuration depends on the board revision and the target audio profile, but the project is intended to run directly on ESP32-S31 hardware with the required audio peripherals and Bluetooth LE Audio features enabled.

## Important note

This repository demonstrates a prototype and development implementation of a live Auracast transmitter. It is suitable for experimentation, product prototyping, and educational use. For production deployment, hardware validation, compliance review, and receiver compatibility testing should be done according to the target market and use environment.

## License

This project is provided as an open hardware/software prototype for experimentation and development. Please check the repository contents for the exact licensing terms before commercial use or redistribution.

## Summary

AudioBroadcaster is a practical example of a low-cost, ESP32-based live audio broadcasting system using Auracast and Bluetooth LE Audio. It is especially relevant for guided tours, exhibitions, public speaking, and live instruction scenarios where a single speaker needs to reach multiple listeners in real time.

If the goal is to position this as a product, a natural product description is:

> AudioBroadcaster is a compact Auracast-enabled live microphone transmitter for guided tours, lectures, and public audio broadcasting.
