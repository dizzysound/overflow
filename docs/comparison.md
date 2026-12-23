# Overflow and other ways to show the main room

This page helps a church compare options for showing the main room on TVs in other rooms. Each
option fits some buildings better than others. Overflow fits best when you already have TVs on the
network and an OBS PC. It is not the right tool for every building.

Figures come from public pages (linked below) and were checked in December 2026. Prices and
vendor claims change, so check them again before you buy. "Varies" means the figure depends on the
product or the network. "Not published" means we found no public figure.

| Option | Delay | Cost | Cabling | Audio sync | Setup effort |
|---|---|---|---|---|---|
| **Overflow** (AirPlay to Apple TV, Roku, UxPlay) | Set per display. End-to-end delay is not published. | Free (GPLv3), plus TVs and receivers you may already own | None new. Uses the LAN or Wi-Fi. | Each display has its own TV delay, with an Auto mode | Low to medium: install the plugin, pair each TV once |
| **YouTube or Facebook stream on the TVs** | 15 s to 1 min, unpredictable ([Epiphan][epiphan]) | Free, plus internet bandwidth | None new | Not adjustable. The delay does not match the room. | Lowest. Set up each TV on its own. |
| **HDMI splitter and cable** (for example OBS Fullscreen Projector) | None ([Epiphan][epiphan]) | Cables and a splitter. Varies. | About 50 ft for copper, 150 ft for fiber ([Epiphan][epiphan]) | The OBS projector output carries no audio ([OBS forum][obs-room]) | Low, but you must run cables |
| **NDI with a decoder at each TV** | Low. NDI HX adds some, and full NDI needs a quiet network ([Epiphan][epiphan]). | About $199 for a BirdDog PLAY box ([Markertek][birddog]), per TV, plus a managed network | A network drop at each TV | Case study: audio in step with video ([SVG Europe][kiloview]) | Medium to high: discovery, switches, bandwidth planning |
| **HDMI over IP** | Vendors say near zero. Figures vary. | About $424 for one StarTech transmitter-and-receiver kit ([Office Depot][startech]). Each extra TV needs another receiver. Other kits vary. | A network drop at each TV | Varies | Medium. Often done by an integrator. |
| **Resi Overflow plan** | LAN delay not published | $1,548 a year, billed annually, for one local-network delivery location ([Resi][resi]). Hardware is extra. Decoder price not published. | Network | Not published | Medium. Hardware and a vendor portal. |
| **RF modulator on coax** | The vendor claims no added delay ([Pro Video Instruments][pvi]) | About $445 for a MINIMOD 2+ modulator ([Pro Video Instruments][pvi]) | Existing coax drops only | The vendor claims lip sync is kept. We found no independent test. | Medium |

## Where each option fits

- **YouTube on the TVs** costs nothing, but the delay is too long for a room where people can also
  see the stage.
- **HDMI** has no delay and is a good choice when the rooms are close and you can run cables.
- **NDI and HDMI over IP** give good picture quality and low delay. They need a receiver at each
  TV and a network that is planned for video.
- **Resi** is a managed service with support. Check the delay on a local network with the vendor.
- **An RF modulator** is a good choice when the building already has coax to every TV. Overflow
  does not claim to match its vendor-stated zero delay.
- **Overflow** needs no new cabling and no receiver beyond an AirPlay-capable TV or box. It adds
  delay that you tune for each display, and it runs only while OBS is running on the PC.

## Sources

[epiphan]: https://www.epiphan.com/blog/overflow-rooms/
[obs-room]: https://obsproject.com/forum/threads/overflow-room-question.152893/
[birddog]: https://www.markertek.com/product/bds-play/birddog-play-4k-ndi-player
[kiloview]: https://www.sportsvideo.org/2025/09/23/from-sound-to-vision-kiloview-ndi-solution-powers-multi-floor-av-distribution-for-full-gospel-assembly/
[startech]: https://www.officedepot.com/a/products/494488/StarTechcom-HDMI-over-IP-Distribution-Kit/
[resi]: https://resi.io/pricing/
[pvi]: https://www.provideoinstruments.com/products/church-hdmi-modulator
