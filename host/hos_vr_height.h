/* (OoT VR) First person's eye heights, cm above Link's feet: the VR tab's Adult height (first-person_height=, 0 Auto) and Child
   height (first-person_height_child=, 0 Auto). The user's choice in the headset for v1.0.0, 4 Dec: adult 155, child 145 (one
   height scaled for child Link could not give both). Adult's Auto is 155 (was 160). Child's Auto is child Link's height as it was
   before the split: the adult's scaled 125 to 160, Auto's from 160 (125 cm), so a player's file without the child row keeps the
   view it had; a new install's first start sets the child row to 145 (gpu/vk/vk_menu.cpp menu_init). Used by host/hos_main.c
   oot_vr_player_eye and vr/body/tracking.inc */
#pragma once
enum { kVrHeightAuto = 155, kVrHeightChildNew = 145, kVrHeightAutoBefore = 160 };
static inline int hos_vr_eye_cm(int adult_cm, int child_cm, int child) {
    if (!child) return adult_cm > 0 ? adult_cm : kVrHeightAuto;
    if (child_cm > 0) return child_cm;
    return (adult_cm > 0 ? adult_cm : kVrHeightAutoBefore) * 125 / 160;
}
