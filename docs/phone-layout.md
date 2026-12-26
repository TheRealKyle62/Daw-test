# Phone layout

`src/ui/device.ts` decides. A phone is a touch screen whose shorter side is 540 px or less, measured on the screen so that the on-screen keyboard can't change the answer. Tablets, and narrow windows on a computer, keep the full layout. View, Layout overrides it and is remembered.

- Styles: `src/ui/phone/phone.css`, all under `:root[data-phone]`, which is `up` or `side`
- Shell, transport, menu sheet: `src/ui/phone/Shell.tsx`. Actions for whatever is selected: `src/ui/phone/actions.tsx`
- Every command stays reachable: the menu sheet lists each menu in full, and searches them
- One finger scrolls unless it starts on a selected clip or another tool is chosen. Two fingers scroll and zoom anywhere
- iPhones send no event for press and hold, so `phone/hold.ts` makes one
- The mixer shows levels, effects, sends or routing, one at a time
- Bouncing starts with the whole session when a clip is selected, because on a phone one nearly always is

Tests: `tests/e2e/mobile.spec.ts`, at 320, 360, 390 and 430 px upright and 667 and 844 px sideways.
