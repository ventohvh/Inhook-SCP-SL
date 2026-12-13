# RobotExpressive

Model by [Tomás Laulhé](https://www.patreon.com/quaternius). Before using this
model on a project, consider supporting the creator's Patreon. CC0 1.0.

Modifications by [Don McCurdy](https://donmccurdy.com/):

- Added three facial expression morph targets
- Converted with FBX2GLTF
- Removed duplicate materials and reduced material metalness


# Chaos preview

`ChaosPreview.ihc` contains the Chaos Insurgency LOD1 model extracted read-only
from the locally installed SCPSL `resources.assets` (GameObject 19101).
`../item-icons/item_100.png` is its body/gloves/helmet texture atlas.
These are game assets, separate from the CC0 robot above.

The 4-second idle cycle is an authored procedural animation on the original
skeleton, with lowered arms, breathing and subtle sway. It is not the game's
original animation clip. The renderer interpolates 32 baked poses every frame.
The packed mesh and texture atlas are included as build resources.
Metadata is in `ChaosPreview.json`.
