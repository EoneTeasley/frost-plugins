// The Frost Trap kit: its lanes, the key each lane plays on, and how General MIDI drum notes land on them.
// One table, read by the library builder; src/trap_kit.hpp carries the same order (checked by tools/check_library.mjs).
export const LANES = [
  { id: 'kick',   name: 'KICK',       key: 36 },
  { id: 'snare',  name: 'SNARE',      key: 38 },
  { id: 'clap',   name: 'CLAP',       key: 39 },
  { id: 'rim',    name: 'RIM',        key: 37 },
  { id: 'hat',    name: 'CLOSED HAT', key: 42 },
  { id: 'ohat',   name: 'OPEN HAT',   key: 46 },
  { id: 'perc',   name: 'COWBELL',    key: 56 },
  { id: 'crash',  name: 'CRASH',      key: 49 },
  { id: 'ride',   name: 'RIDE',       key: 51 },
  { id: 'tomlo',  name: 'LOW TOM',    key: 45 },
  { id: 'tomhi',  name: 'HIGH TOM',   key: 48 },
  { id: 'snap',   name: 'SNAP',       key: 40 },
  { id: 'shaker', name: 'SHAKER',     key: 70 },
  { id: 'b808',   name: '808',        key: -1 },   // pitched: its notes are the 808's notes, played by the Frost 808 engine
];
export const LANE = Object.fromEntries(LANES.map((l, i) => [l.id, i]));
// The tuned closed-hat strip, the same keys as Frost Chip's drum kit: 60..84, 84 = the normal hat, a semitone a key.
export const HAT_STRIP_LO = 60, HAT_STRIP_TOP = 84;
// General MIDI drum note -> lane (anything not listed is dropped and counted by the builder)
export const GM = {
  35: 'kick', 36: 'kick', 37: 'rim', 38: 'snare', 39: 'clap', 40: 'snare', 41: 'tomlo', 42: 'hat', 43: 'tomlo', 44: 'hat',
  45: 'tomlo', 46: 'ohat', 47: 'tomhi', 48: 'tomhi', 49: 'crash', 50: 'tomhi', 51: 'ride', 52: 'crash', 53: 'ride', 54: 'shaker',
  55: 'crash', 56: 'perc', 57: 'crash', 59: 'ride', 69: 'shaker', 70: 'shaker', 82: 'shaker',
};
