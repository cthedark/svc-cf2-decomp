"""Items that show the same lettering tiles (a town map place label and the label baked into
its story background): one group, drawn once."""
PAIRS = {
    "town.place_school": "bg.0", "town.place_park": "bg.5", "town.place_duel_room": "bg.15",
    "town.place_gof_hideout": "bg.13", "town.place_lab": "bg.12", "town.place_muland": "bg.11",
    "town.place_church": "bg.10", "town.place_cp_ship": "bg.9", "town.place_vanguard": "bg.8",
    "town.place_lost_world": "bg.7", "town.place_joyjoy": "bg.6", "town.place_rooftop": "bg.3",
    "town.place_vs_corp": "bg.14",
}
GROUP = {}
for t, b in PAIRS.items():
    GROUP[t] = t
    GROUP[b] = t
