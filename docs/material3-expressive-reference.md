# Material 3 Expressive reference for DuxRoon

Checklist the UI code is measured against. Behaviour copies the official Roon app; visuals follow DMS (Dux Modular Shell) and Material 3 Expressive (M3E).

## 0. How to read this

Every number carries a source tag.

| Tag | Meaning |
|---|---|
| `[m3: components/sliders/specs]` | m3.material.io page, path as in the URL |
| `[compose: SliderTokens.kt]` | Compose Material3 token file (androidx/androidx @ ac364f3c, 2026-11-18) |
| `[derived]` | Arithmetic on sourced numbers (sums of padding and icon size, mostly) |
| `[DuxRoon: Ui.qml]` | What the code does now |

Rules used while writing this:

- Compose token names are quoted as in the raw files. `ShapeKeyTokens.CornerFull` is resolved through `ShapeTokens.kt` to a number where one exists.
- When m3 pages and Compose tokens disagree, both are listed and neither is picked.
- "Not in sources" means the files I was given do not contain it. It is never filled from memory.
- dp is treated as 1 logical px in QML, scaled by the same factor as the rest of the UI.

### Gaps in the sources

| Missing | Effect |
|---|---|
| `TypefaceTokens.kt` | Numeric font weights unknown. Only the names Regular, Medium, Bold exist. |
| `ElevationTokens.kt` | Level0 to Level4 are named, never converted to dp or shadow values. |
| Shape library page | Only "35 shapes" is stated. No shape names. |
| Search specs, carousel specs | Only the overview pages were saved. No dimensions for either. |
| Vertical menu, nav rail, floating toolbar, progress indicator measurement diagrams | They are images on the m3 pages. Only token files give numbers. |
| Button group pressed width change | Described as "briefly changes width of itself and neighbours". The amount is not given. |
| Spacing, cards, dialogs, text fields, app bars, navigation bar | Pages not downloaded. |
| DMS source | Not available. The "DMS" column in section 6 only says what `Ui.qml` comments and `DmsTheme.cpp` attest. |

## 1. What M3 Expressive is

Sources: [m3: blog/building-with-m3-expressive], [m3: styles/motion/overview/how-it-works].

- An evolution of Material 3, not a new version. "We're not deprecating M3, and this isn't 'M4'." Announced May 2025.
- Research claim from the blog: 46 studies, more than 18,000 participants. Expressive designs were preferred by all ages, and people spotted key UI elements up to four times faster.
- New or updated pieces: 14 components (app bars, button groups, common buttons, extended FAB, FAB menu, FABs, icon buttons, loading indicator, navigation bar, navigation rail, progress indicators, sliders, split button, toolbars), a motion-physics system, emphasized type styles, an expanded shape library (35 shapes) with morphing, and more vibrant color schemes.
- Later additions on the pages: vertical menus (Nov 2025), expressive lists (Dec 2025), uncontained multi-aspect-ratio carousel (Nov 2025), language-height typography (Aug 2026).

The seven expressive tactics [m3: blog/building-with-m3-expressive]:

1. Use a variety of shapes. Mix round and square for tension. Smaller shapes can make essential actions look less important.
2. Rich, nuanced color. Use contrast between primary, secondary and tertiary roles to prioritise actions.
3. Guide attention with typography. Emphasized styles, heavier weights, larger sizes.
4. Contain content for emphasis. Group it, give the most important content the most space and the brightest surface.
5. Fluid, natural motion. Shape morph, surface effects, the motion springs.
6. Leverage component flexibility. Adapt controls to context.
7. Combine tactics into hero moments. "Stick to one or two hero moments in your product." Ask whether the interaction is emotionally impactful and whether it is a key interaction.

What this means for DuxRoon (my reading, not a source claim): the transport (play, seek, volume) and the now-playing view are the candidates for hero moments. Everything else should be calm and consistent: pill at rest, squarer when pressed, springs on shape and position, color fades on state.

## 2. Motion physics

Sources: [m3: styles/motion/overview/how-it-works], [m3: styles/motion/overview/specs], [compose: ExpressiveMotionTokens.kt], [compose: StandardMotionTokens.kt], [compose: MotionTokens.kt].

### 2.1 Model

- A spring is stiffness + damping (ratio) + initial velocity. Higher stiffness settles faster. Damping ratio 1 removes bounce entirely. [m3: how-it-works]
- Two schemes: expressive (overshoots, for most situations, hero moments, key interactions) and standard (minimal bounce, utilitarian). The scheme is chosen product-wide, not inside the token name. A product can swap per element. [m3: how-it-works]
- Two kinds:
  - Spatial: anything that moves. x/y position, rotation, size, corner radius. Overshoots and bounces into place.
  - Effects: color and opacity. No overshoot.
- Three speeds each: fast, default, slow. [m3: how-it-works]

| Speed | Spatial example | Effects example |
|---|---|---|
| Fast | Small components: switches, buttons | Color change of the switch handle |
| Default | Animations covering part of the screen: bottom sheet, expanded nav rail | Opacity of content inside a nav rail |
| Slow | Full-screen animations | Full-screen content refresh |

[m3: how-it-works]. "Most motion should use the default speed, while smaller elements may use fast and larger elements may use slow."

- Exact token values differ per device class (wearable, phone, tablet). The numbers below are the Compose set. [m3: how-it-works]

### 2.2 Spring tokens (Compose)

| Token | Expressive damping | Expressive stiffness | Standard damping | Standard stiffness |
|---|---|---|---|---|
| fast spatial | 0.6 | 800 | 0.9 | 1400 |
| default spatial | 0.8 | 380 | 0.9 | 700 |
| slow spatial | 0.8 | 200 | 0.9 | 300 |
| fast effects | 1.0 | 3800 | 1.0 | 3800 |
| default effects | 1.0 | 1600 | 1.0 | 1600 |
| slow effects | 1.0 | 800 | 1.0 | 800 |

Source: [compose: ExpressiveMotionTokens.kt] and [compose: StandardMotionTokens.kt]. Effects springs are identical in both schemes.

### 2.3 Web conversion (cubic-bezier + duration)

Source: [m3: styles/motion/overview/specs]. Format is `x1, y1, x2, y2`, then duration. The page says to use springs when possible, and these curves "for animations without interruptions or gestures".

| Spring | Curve | Duration |
|---|---|---|
| Expressive fast spatial | 0.42, 1.67, 0.21, 0.90 | 350 ms |
| Expressive default spatial | 0.38, 1.21, 0.22, 1.00 | 500 ms |
| Expressive slow spatial | 0.39, 1.29, 0.35, 0.98 | 650 ms |
| Expressive fast effects | 0.31, 0.94, 0.34, 1.00 | 150 ms |
| Expressive default effects | 0.34, 0.80, 0.34, 1.00 | 200 ms |
| Expressive slow effects | 0.34, 0.88, 0.34, 1.00 | 300 ms |
| Standard fast spatial | 0.27, 1.06, 0.18, 1.00 | 350 ms |
| Standard default spatial | 0.27, 1.06, 0.18, 1.00 | 500 ms |
| Standard slow spatial | 0.27, 1.06, 0.18, 1.00 | 750 ms |
| Standard fast effects | 0.31, 0.94, 0.34, 1.00 | 150 ms |
| Standard default effects | 0.34, 0.80, 0.34, 1.00 | 200 ms |
| Standard slow effects | 0.34, 0.88, 0.34, 1.00 | 300 ms |

In QML, `Easing.BezierSpline` takes `[x1, y1, x2, y2, 1, 1]`, which is the form `Ui.qml` already uses.

### 2.4 Which to use for what

| Animating | Token | Source |
|---|---|---|
| Corner radius morph on press or select (buttons, icon buttons, split button, chips, list items) | fast spatial | Radius is "rounded corners", listed under spatial. Buttons are "small components". [m3: how-it-works] |
| Handle width change on sliders, switch handle size and position | fast spatial | Switch and button are the examples for fast. [m3: how-it-works] |
| State layer, color change, icon fill swap | fast effects | [m3: how-it-works] |
| Menu or popup appearing (scale/position) | default spatial for large popups, fast spatial for small menus | Not specified for menus in sources. This is my pick from the speed table. |
| Menu or popup opacity | default effects | Same caveat. |
| Side sheet slide-in, expanded rail expand | default spatial | "partially cover the screen, such as bottom sheet and expanded navigation rail". [m3: how-it-works] |
| Page transitions, full content refresh | slow | [m3: how-it-works] |

Scheme: expressive for the component morphs above, standard (or default spatial with no bounce) where bounce would look like jitter, such as scrolling lists and large layout changes. Which scheme DMS uses is not in the sources.

### 2.5 Legacy easing and duration (fallback)

The m3 page says these "are used by the legacy system" and are "currently used for animating transitions". [m3: styles/motion/overview/specs]

Durations (ms) [compose: MotionTokens.kt]:

| Short 1/2/3/4 | Medium 1/2/3/4 | Long 1/2/3/4 | Extra long 1/2/3/4 |
|---|---|---|---|
| 50 / 100 / 150 / 200 | 250 / 300 / 350 / 400 | 450 / 500 / 550 / 600 | 700 / 800 / 900 / 1000 |

Easing (cubic-bezier) [compose: MotionTokens.kt]:

| Name | Value |
|---|---|
| Standard / Emphasized | 0.2, 0, 0, 1 |
| Standard accelerate | 0.3, 0, 1, 1 |
| Standard decelerate | 0, 0, 0, 1 |
| Emphasized accelerate | 0.3, 0, 0.8, 0.15 |
| Emphasized decelerate | 0.05, 0.7, 0.1, 1 |
| Legacy | 0.4, 0, 0.2, 1 |
| Legacy accelerate | 0.4, 0, 1, 1 |
| Legacy decelerate | 0, 0, 0.2, 1 |
| Linear | 0, 0, 1, 1 |

### 2.6 What the spring numbers do

Computed here by stepping a unit-mass spring (Compose's convention, assumed, not stated on the m3 pages). `[derived]`

| Token | Peak overshoot | Time to stay within 1% |
|---|---|---|
| Expressive fast spatial | 9.5% | about 220 ms |
| Expressive default spatial | 1.5% | about 325 ms |
| Expressive slow spatial | 1.5% | about 450 ms |
| Standard spatial (all speeds) | about 0.15% | 137 to 296 ms |
| Any effects spring | none | 108 to 235 ms |

So the visible bounce of the expressive scheme lives in fast spatial. Default and slow spatial overshoot by about 1.5%, which reads as a soft landing. The web durations in 2.3 are longer than the settle times because they include the tail.

## 3. Shape

Sources: [m3: styles/shape/corner-radius-scale], [m3: styles/shape/overview-principles], [m3: styles/shape/shape-morph], [compose: ShapeTokens.kt].

### 3.1 Corner scale

| M3 token | dp | Compose name | DMS Shape.js key |
|---|---|---|---|
| None | 0 | CornerNone | none (no key) |
| Extra small | 4 | CornerExtraSmall | xs (4) |
| Small | 8 | CornerSmall | s (8) |
| Medium | 12 | CornerMedium | m (12) |
| Large | 16 | CornerLarge | l (16) |
| Large increased | 20 | CornerLargeIncreased | lIncreased (20) |
| Extra large | 28 | CornerExtraLarge | xl (28) |
| Extra large increased | 32 | CornerExtraLargeIncreased | xlIncreased (32) |
| Extra extra large | 48 | CornerExtraExtraLarge | xxl (48) |
| Full | half the shorter side (`CircleShape`) | CornerFull | computed by `fullRadius()` |
| (not an M3 token) | | | xxs (2) |

- m3 says ten styles. M3E added large increased, extra large increased and extra extra large. Full used to be "50% of component size" and is now a real `full`. [m3: overview-principles]
- Per-corner value tokens exist for all of these (`CornerValueSmall` etc.) and are used for inner corners. [compose: ShapeTokens.kt]
- Asymmetric presets: ExtraLargeTop (28 top, 0 bottom), ExtraSmallTop (4 top), LargeTop (16 top), LargeStart (16 left), LargeEnd (16 right). [compose: ShapeTokens.kt]
- Asymmetric shapes are for closely grouped items (menus, split buttons). The inner-corner component tokens map to the per-corner value tokens. [m3: corner-radius-scale]

### 3.2 Principles

- Default for rectangles is fully rounded in every corner. Individual corners can be changed. [m3: overview-principles]
- Tension: mix round and square. "Adding tension creates more dynamic design." [m3: overview-principles]
- Shape is versatile, not semantic. Do not assign fixed meaning to one shape. [m3: overview-principles]
- Use abstract shapes sparingly and on imagery or decoration, not on text-heavy containers. [m3: overview-principles, corner-radius-scale]
- Do not put large or full corners on information-dense components such as cards. [m3: corner-radius-scale]
- Optical roundness for nested shapes: inner radius = outer radius minus padding (example 48 - 14 = 34). Do not reuse the same radius for nested objects. [m3: corner-radius-scale]
- Customizing: remap a style (changes everything on it) or remap one component to another style. Round can become cut. [m3: corner-radius-scale]

### 3.3 Shape morph

- Shape morph is used by the standard button group and the loading indicator. It uses the expressive motion scheme by default. Web morph is not available. [m3: shape-morph]
- Morph to show interaction state, an action in progress, or a change in the environment. It should respond to tap, release, press and so on. [m3: overview-principles]
- For rectangle components this reduces to animating corner radii with the fast spatial spring (see 2.4). The pressed and selected targets per component are in section 5.

### 3.4 Shape library

35 shapes, available in Figma and Jetpack Compose. Names are not given in the sources. Use for decorative moments (avatars, image crops, loading), not for text containers. [m3: overview-principles, blog/building-with-m3-expressive]

## 4. Typography

Sources: [m3: styles/typography/type-scale-tokens], [m3: styles/typography/applying-type], [m3: styles/typography/overview], [compose: TypeScaleTokens.kt].

### 4.1 Baseline scale

Size / line height in sp (web: px), tracking in sp. Weight is a name only (see section 0).

| Style | Size | Line height | Tracking | Weight | Typeface slot |
|---|---|---|---|---|---|
| Display large | 57 | 64 | -0.25 | Regular | Brand |
| Display medium | 45 | 52 | 0 | Regular | Brand |
| Display small | 36 | 44 | 0 | Regular | Brand |
| Headline large | 32 | 40 | 0 | Regular | Brand |
| Headline medium | 28 | 36 | 0 | Regular | Brand |
| Headline small | 24 | 32 | 0 | Regular | Brand |
| Title large | 22 | 28 | 0 | Regular | Brand |
| Title medium | 16 | 24 | 0.15 | Medium | Plain |
| Title small | 14 | 20 | 0.1 | Medium | Plain |
| Body large | 16 | 24 | 0.5 | Regular | Plain |
| Body medium | 14 | 20 | 0.25 | Regular | Plain |
| Body small | 12 | 16 | 0.4 | Regular | Plain |
| Label large | 14 | 20 | 0.1 | Medium | Plain |
| Label medium | 12 | 16 | 0.5 | Medium | Plain |
| Label small | 11 | 16 | 0.5 | Medium | Plain |

[compose: TypeScaleTokens.kt]. Roboto is the default for both slots. Brand is for large, expressive styles, Plain for readability at small sizes. [m3: type-scale-tokens]

### 4.2 Emphasized variants

Same size, line height and tracking as baseline. Only the weight changes. [compose: TypeScaleTokens.kt]. The file carries the comment "TODO update with the generated tokens once available", so treat the weights as provisional.

| Emphasized styles | Weight |
|---|---|
| Display L/M/S, Headline L/M/S, Title large, Body L/M/S | Medium |
| Title medium, Title small, Label L/M/S | Bold |

- The m3 page says the emphasized styles have "a higher weight and other minor adjustments". The Compose file shows weight only. [m3: type-scale-tokens]
- Where to use: selection, actions, headlines, badges, primary-action buttons, extended FAB, selected list items, selected menu items, unread items. Components do not use emphasized styles by default. Swap the token (`md.sys.typescale.emphasized.display-large`). [m3: type-scale-tokens]
- Use emphasized on text that already uses weight. Use it selectively to show state. [m3: type-scale-tokens]

### 4.3 Rules from the pages

- Line height: about 1.2x size for title, headline, display. About 1.5x for body and label. [m3: applying-type]
- Tabular figures for values that change (clocks, time codes). A music player using label style for the timecode is the page's own example. [m3: applying-type]
- Contrast: 4.5:1 for small text, 3:1 for large. Default text color is on-surface, on-surface-variant is the alternative. Links are underlined and primary (or tertiary). [m3: applying-type]
- Scale basis: Major Second (1.125), base 14. Do not change sizes when customizing, adjust line height and tracking. [m3: type-scale-tokens]
- Font size units: Android sp, web rem (sp / 16). Tracking in em = tracking / size. [m3: type-scale-tokens]
- Language height: small (Latin, Cyrillic, Greek, Hebrew), medium about 7% taller (Chinese, Japanese, Korean, Arabic, Thai, Vietnamese, most others), large about 30% (Burmese, Telugu), extra large about 100% (Nastaliq). Default to medium. Components with fixed heights are built for small and may not adapt. [m3: type-scale-tokens]. Relevant to Roon: Japanese and Korean titles are common, so fixed-height rows need slack.

## 5. Components

All dimensions in dp. "Round" means fully rounded (`CornerFull`), "square" means the per-size square radius below.

### 5.1 State layers and disabled

- Hover 8%, focus 10%, pressed 10%, disabled 10%. [m3: components/icon-buttons/specs state diagrams]
- Disabled content: 38% opacity. Disabled filled container: on-surface at 10%. Disabled slider active track 38%, inactive track 12%. [compose: FilledButtonTokens.kt, SliderTokens.kt]
- Selected state is expressed by container color and shape, not by a state layer, except split buttons. [m3: buttons/specs, split-button/specs]

### 5.2 Buttons (XS to XL)

Sources: [m3: components/buttons/specs], [compose: ButtonXSmallTokens.kt ... ButtonXLargeTokens.kt, FilledButtonTokens.kt].

| | XS | S (default) | M | L | XL |
|---|---|---|---|---|---|
| Height | 32 | 40 | 56 | 96 | 136 |
| Leading and trailing padding | 16 | 16 | 24 | 48 | 64 |
| Icon size | 20 | 20 | 24 | 32 | 40 |
| Icon to label gap | 8 | 8 | 8 | 12 | 16 |
| Outline width | 1 | 1 | 1 | 2 | 3 |
| Rest, round | full | full | full | full | full |
| Rest, square | 12 | 12 | 16 | 28 | 28 |
| Pressed (both shapes) | 8 | 8 | 12 | 16 | 16 |
| Selected, from round | 12 | 12 | 16 | 28 | 28 |
| Selected, from square | full | full | full | full | full |

- Pressed and square values match between [m3: buttons/specs corner table] and the Compose `PressedContainerShape`/`ContainerShapeSquare` tokens. Selected values are the m3 rule: a toggle's resting shape flips between round (unselected) and square (selected), and the reverse if it rests square. Note `SelectedContainerShapeRound` and `SelectedContainerShapeSquare` in `Button*Tokens` are named by the resulting shape, but in `*IconButtonTokens` they are named by the resting shape, so they read as opposites. Follow the m3 rule.
- Small button padding: 16 recommended. 24 "not recommended". [m3: buttons/specs]
- Icon size 20 for leading and trailing in small and below. [m3: buttons/specs differences from M2]
- Target size: XS and S need a 48x48 target. [m3: buttons/specs]
- Variants: default and toggle. Color styles: elevated, filled, tonal, outlined, text. No toggle text button. [m3: buttons/specs]
- Label type per size is not in the sources. The m3 typography page says buttons use label large. Use sentence case, concise labels. [m3: applying-type, buttons/overview]

Colors (container / content) [m3: buttons/specs]:

| Style | Default | Toggle unselected | Toggle selected |
|---|---|---|---|
| Elevated | surface container low / primary | surface container low / primary | primary / on primary |
| Filled | primary / on primary | surface container / on surface variant | primary / on primary |
| Tonal | secondary container / on secondary container | secondary container / on secondary container | secondary / on secondary |
| Outlined | outline variant (outline) / on surface variant | same | inverse surface / inverse on surface |
| Text | primary | none | none |

Use: filled for the one primary action ("Play"), tonal for secondary actions, outlined or text for tertiary. DuxRoon uses S for page actions and XS for dense rows.

### 5.3 Icon buttons

Sources: [m3: components/icon-buttons/specs], [compose: XSmallIconButtonTokens.kt ... XLargeIconButtonTokens.kt, IconButtonTokens.kt, FilledIconButtonTokens.kt, FilledTonalIconButtonTokens.kt].

| | XS | S (default) | M | L | XL |
|---|---|---|---|---|---|
| Height | 32 | 40 | 56 | 96 | 136 |
| Icon | 20 | 24 | 24 | 32 | 40 |
| Padding narrow (each side) | 4 | 4 | 12 | 16 | 32 |
| Padding default (each side) | 6 | 8 | 16 | 32 (token "Uniform") | 48 |
| Padding wide (each side) | 10 | 14 | 24 | 48 | 72 |
| Width narrow `[derived]` | 28 | 32 | 48 | 64 | 104 |
| Width default `[derived]` | 32 | 40 | 56 | 96 | 136 |
| Width wide `[derived]` | 40 | 52 | 72 | 128 | 184 |
| Round | full | full | full | full | full |
| Square | 12 | 12 | 16 | 28 | 28 |
| Pressed | 8 | 8 | 12 | 16 | 16 |
| Outline | 1 | 1 | 1 | 2 | 3 |

- Color styles: filled, tonal, outlined, standard. Standard has no container at rest. [m3: icon-buttons/specs]
- Toggle: round unselected becomes square selected (or the reverse). Selected icon is the filled glyph, unselected is outlined. [m3: icon-buttons/overview, specs]
- Toggle colors [m3: icon-buttons/specs]:

| Style | Default | Unselected | Selected |
|---|---|---|---|
| Filled | primary / on primary | surface container / on surface variant | primary / on primary |
| Tonal | secondary container / on secondary container | same | secondary / on secondary |
| Outlined | outline variant / on surface variant | same | inverse surface / inverse on surface |
| Standard | on surface variant | on surface variant | primary |

- XS and S need a 48x48 target. On web, show a tooltip on hover. [m3: icon-buttons/specs, overview]

### 5.4 Button groups

Sources: [m3: components/button-groups/specs], [compose: ButtonGroupSmallTokens.kt, ConnectedButtonGroupSmallTokens.kt].

Standard group: invisible container, spacing between buttons. Pressing or selecting a button changes its shape and width and, briefly, the width of its neighbours. The amount is not given. Used with shape morph and the expressive scheme. [m3: button-groups/specs, shape-morph]

| | XS | S | M | L | XL |
|---|---|---|---|---|---|
| Standard group gap | 18 | 12 | 8 | 8 | 8 |
| Connected group gap | 2 | 2 | 2 | 2 | 2 |
| Connected inner corner | 4 | 8 | 8 | 16 | 20 |

- Connected: round outside (full), square inside with the inner corner above. Selecting only reshapes that button, neighbours are untouched. Selected inner corner is 50% (full). Pressed inner corner for S is 4. [m3: button-groups/specs], [compose: ConnectedButtonGroupSmallTokens.kt]
- Compose check for S: container 40, standard gap 12, connected gap 2, inner 8, pressed inner 4, selected inner 50%. Matches the m3 table. [compose]
- Connected groups replace segmented buttons ("deprecated in the expressive update"). [m3: button-groups/overview]
- Selection modes: single-select, multi-select, selection-required. Works with buttons and icon buttons. No standard icon buttons or text buttons inside (no container). [m3: button-groups/specs]
- XS and S connected groups: 48 target and 48 minimum width. [m3: button-groups/specs]

Use: the transport row (shuffle, repeat, radio) as a connected toggle group, or view switchers (Albums grid/list) instead of segmented buttons.

### 5.5 Split button

Sources: [m3: components/split-button/specs], [compose: SplitButton*Tokens.kt].

| | XS | S | M | L | XL |
|---|---|---|---|---|---|
| Height | 32 | 40 | 56 | 96 | 136 |
| Gap between segments | 2 | 2 | 2 | 2 | 2 |
| Leading segment padding (lead / trail) | 12 / 10 | 16 / 12 | 24 / 24 | 48 / 48 | 64 / 64 |
| Trailing segment padding (lead / trail) | 13 / 13 | 13 / 13 | 15 / 15 | 29 / 29 | 43 / 43 |
| Trailing icon | 22 | 22 | 26 | 38 | 50 |
| Trailing segment width `[derived]` | 48 | 48 | 56 | 96 | 136 |
| Inner corner, rest | 4 | 4 | 4 | 8 | 12 |
| Inner corner, hovered | 8 | 12 | 12 | 20 | 20 |
| Inner corner, pressed | 8 | 12 | 12 | 20 | 20 |
| Inner corner, trailing selected | 50% | 50% | 50% | 50% | 50% |
| Menu icon offset when unselected | -1 | -1 | -2 | -3 | -6 |

- Outer corners are full (50%). [compose: SplitButtonXSmallTokens.kt `OuterCornerCornerSizePercent`, others `ContainerShape = CornerFull`]
- Compose inner corners resolve as: XS rest XS(4), hover/press S(8). S rest XS(4), hover/press M(12). M rest XS(4), hover/press M(12). L rest S(8), hover/press LargeIncreased(20). XL rest M(12), hover/press LargeIncreased(20). The m3 page lists the rest values 4, 4, 4, 8, 12 and agrees. [compose, m3]
- Colors are the button colors (elevated, filled, tonal, outlined). Color does not change when selected, only a state layer is applied. The trailing segment's icon spins and becomes centered when the menu is open. [m3: split-button/specs, overview]
- Leading segment may hold icon, label or both. The trailing segment always holds the menu icon. [m3: split-button/specs]
- Text and icons are optically centered when the segments are asymmetric. [m3: split-button/specs]

Use: Roon's "Play now" with its other play actions.

### 5.6 Sliders

Sources: [m3: components/sliders/specs], [compose: SliderTokens.kt] (XS only in Compose).

| | XS | S | M | L | XL |
|---|---|---|---|---|---|
| Track height | 16 | 24 | 40 | 56 | 96 |
| Handle height | 44 | 44 | 52 | 68 | 108 |
| Handle width (rest) | 4 | 4 | 4 | 4 | 4 |
| Track shape [m3] | 8 | 8 | 12 | 16 | 28 |
| Inset icon | none | none | 24 | 24 | 32 |

- Compose `SliderTokens` shapes: active track, inactive track, handle and stop indicator are all `CornerFull`. The m3 "track shape" row gives smaller numbers (8/8/12/16/28). They conflict, and which one the inner end uses is not stated. For XS, 8 is exactly half the 16 track height, so both agree there.
- Handle width: 4 rest, hover 4, focus 2, pressed 2 (narrows when pressed). Disabled 4. [compose: SliderTokens.kt]
- Gap between handle and each track: 6 (`ActiveHandleLeadingSpace`, `ActiveHandleTrailingSpace`, `ActiveHandlePadding` all 6). [compose]
- Stop indicator: 4 dp circle, 6 from the track end, color secondary container on the inactive side. Hover, focus and pressed stop color is primary. [compose]
- Value indicator: label container 48 wide x 44 high, inverse surface container, inverse on surface label in Label Large, 12 above the handle. [m3: sliders/specs], [compose: SliderTokens.kt]
- Colors: active track primary, inactive secondary container, handle primary. Inset icon on-primary (active side) and on-secondary-container (inactive side). Disabled: on-surface 38% (active, handle), 12% (inactive). [m3, compose]
- Variants: standard, centered (starts from the middle), range. Stops configuration replaces "discrete". Horizontal and vertical. [m3: sliders/specs]
- Guidance: show the full range, and "the slider value should take effect immediately". [m3: sliders/overview]
- Handle width change is motion on a spatial spring (2.4).

Use: seek bar and volume. A track thinner than 16 (XS) is not an M3E size.

### 5.7 Progress indicators

Sources: [m3: components/progress-indicators/specs], [compose: LinearProgressIndicatorTokens.kt, CircularProgressIndicatorTokens.kt, ProgressIndicatorTokens.kt].

| | Linear | Circular |
|---|---|---|
| Default thickness (active and track) | 4 | 4 |
| Container height / size | 4 (flat), 10 wave height | 40 (flat), 48 wave size |
| Wave amplitude | 3 | 1.6 |
| Wavelength | 40 (indeterminate: 20) | 15 |
| Gap between active and track | 4 | 4 |
| Stop indicator | 4, trailing space 0 | none given |

- Colors: active primary, track secondary container, stop indicator primary. All shapes full. [compose: ProgressIndicatorTokens.kt]
- Thickness is configurable in M3E ("thicker variants are sample measurements"). Wavy is an option for both. Amplitude is measured from the center line to the peak, wavelength from peak to peak. Use one configuration for all instances of a process. [m3: progress-indicators/specs, overview]
- Linear indicator is inset 4 from the screen edge. [m3: progress-indicators/specs]
- The wavy thickness amplitude relationships beyond the defaults are not in the sources.

### 5.8 Loading indicator

Sources: [m3: components/loading-indicator/specs, overview], [compose: LoadingIndicatorTokens.kt].

- Shape-morphing indicator for waits under 5 seconds. Replaces most indeterminate circular indicators. Never decorative. Not for processes that go from indeterminate to determinate. Used for pull to refresh.
- Active size 38 inside a 48x48 container (margins). Container shape full.
- Color: active primary. Contained variant: primary container with on-primary-container active shape.

Use: fetching albums, browsing the Core, search. Use progress indicators for known progress (sync, import).

### 5.9 Toolbars

Sources: [m3: components/toolbars/specs, overview], [compose: DockedToolbarTokens.kt, FloatingToolbarTokens.kt].

| | Docked | Floating |
|---|---|---|
| Height | 64 | 64 |
| Shape | none (0) | full |
| Leading / trailing padding | 16 | 8 |
| Gap between items | min 4, max 32 | 4 |
| External margin | none | 16 |
| Color, standard | surface container | surface container |
| Color, vibrant | n/a in tokens | primary container |

- m3 text: all toolbars 64 high, center-aligned, equal padding between items, minimum outside padding 16 (docked). Centered items use 8 between them. [m3: toolbars/specs]
- Slots hold icon buttons, buttons and text fields. Floating can be horizontal or vertical and can pair with a FAB. Docked replaces the bottom app bar. Do not show with a navigation bar. [m3: toolbars/overview]
- Standard slot colors: filled button primary/on primary, toggle tonal button secondary container, standard icon button primary. Vibrant: toggle tonal uses surface container (selected) with on-surface, unselected on primary container. [m3: toolbars/specs], [compose: FloatingToolbarTokens.kt]

Use: the player footer is closest to a docked toolbar. A floating toolbar fits selection actions over a track list.

### 5.10 Navigation rail

Sources: [m3: components/navigation-rail/specs, overview], [compose: NavigationRailCollapsedTokens.kt, NavigationRailExpandedTokens.kt, NavigationRailHorizontalItemTokens.kt, NavigationRailVerticalItemTokens.kt, NavigationRailBaselineItemTokens.kt, NavigationRailColorTokens.kt].

| | Collapsed | Expanded |
|---|---|---|
| Width | 96 (narrow 80) | min 220, max 360 |
| Top space | 44 | 44 |
| Item vertical gap | 4 | n/a |
| Container shape | none | none (modal: large, 16) |
| Container color | surface | surface (modal: surface container) |
| Modal elevation | n/a | Level2 (dp not in sources) |

| Item | Vertical (collapsed) | Horizontal (expanded) |
|---|---|---|
| Active indicator | 56 wide x 32 high | full width of rail minus padding, 56 high |
| Icon to label gap | 4 | 8 |
| Leading space | 16 | 16 |
| Label type | Label medium | Label large |
| Icon | 24 [compose: baseline item] | 24 |

- Indicator shape: only the baseline token is in the sources (`CornerFull`). The shape for the M3E collapsed and expanded items is not stated. The m3 page says "item container hugs its contents" and the target spans the rail's full width.
- Colors: active indicator secondary container, active icon on-secondary-container, active label secondary (vertical) or on-secondary-container (horizontal), inactive icon and label on-surface-variant, state layers on-secondary-container. [m3: navigation-rail/specs], [compose: NavigationRailColorTokens.kt]
- 3 to 7 destinations plus an optional FAB. Always in the same place. Collapsed and expanded share a look and can animate between each other. Hide-when-collapsed is an option. Modal expanded is an option. [m3: navigation-rail/overview]
- Baseline rail (not recommended): item container 64, indicator padding 16 leading and trailing, indicator full, icon 24, icon to label 8, container vertical space 6, header space min 40. [compose: NavigationRailBaselineItemTokens.kt]
- Navigation drawers are replaced by the expanded rail in M3E. [m3: navigation-rail/overview]

Use: the DuxRoon sidebar is an expanded rail. Section labels ("Browse", "My Library") are not covered by the rail page.

### 5.11 Menus

Sources: [m3: components/menus/specs, overview], [compose: MenuTokens.kt, StandardMenuTokens.kt, VibrantMenuTokens.kt, SegmentedMenuTokens.kt].

M3E "vertical menu" (recommended for new designs). The Compose file `SegmentedMenuTokens.kt` carries the dimensions. I read it as the grouped (segmented) layout of the vertical menu. The names are Compose's, the reading is mine.

| Token | Value |
|---|---|
| Container shape | large (16) |
| Group container color | surface container low |
| Group padding | 4 |
| Group shape | small (8) |
| Gap between segments | 2 (horizontal layout: 2) |
| `Item` | 44 (I read this as item height) |
| Item leading / trailing space | 16 / 16 |
| Item top / bottom space | 8 / 8 |
| Gap between icon and label | 12 |
| Leading and trailing icon | 20 |
| Item shape | extra small (4) |
| First and last child shape | medium (12), inner corner extra small (4) |
| Selected item shape | medium (12) |
| Active container shape (submenu open on this menu) | 24 |
| Inactive container shape | small (8) |
| Label / supporting / trailing text | Body large / Body medium / Label small |
| Elevation | Level2 (dp not in sources) |

- Horizontal items in this file: top/bottom 6, leading/trailing 12, between 12, icon-only items 16 all around, hovered/focused/pressed shape medium (12), selected shapes full. [compose: SegmentedMenuTokens.kt]
- Colors, standard: container surface container low, item label on-surface, icons on-surface-variant, selected container tertiary container with on-tertiary-container. Vibrant: container tertiary container, label and icons on-tertiary-container, selected container tertiary with on-tertiary. Disabled 38%. [compose: StandardMenuTokens.kt, VibrantMenuTokens.kt, m3: menus/specs]
- Focus indicator color: secondary. [compose]
- Shape morph: as focus moves between submenus, the corner changes to highlight the active menu. Gaps or dividers separate groups. [m3: menus/specs]
- Vibrant menus are more prominent, "used sparingly". [m3: menus/specs]
- Timing for menu open and close is not in the sources.
- Baseline menu (still available): width 112 min to 280 max, corner 4 (`MenuTokens.ContainerShape = CornerExtraSmall`), item height 48, padding 12 left and right, gap 12, divider 1 high with 8 above and below, icons 24, container surface container, selected item secondary container with on-secondary-container. [m3: menus/specs], [compose: MenuTokens.kt]. Differs from the vertical menu (4 vs 16 corners, 48 vs 44 item, 24 vs 20 icons, 12 vs 16 padding).
- FAB menu on web: 4 gap between FAB and menu recommended. [m3: fab-menu/specs]

Use: context menus on albums and tracks, the split button's menu, sort/filter menus.

### 5.12 Lists

Sources: [m3: components/lists/specs, overview], [compose: ListTokens.kt].

Expressive list (Dec 2025). Standard or segmented style. Selection modes: single-action, multi-action, single-select, multi-select. Expand and swipe interactions (swipe only on Android Views). [m3: lists/specs]

| Token | Value |
|---|---|
| Item height, one / two / three line | 56 / 72 / 88 |
| Item leading / trailing space | 16 / 16 |
| Item top / bottom space | 10 / 10 |
| Gap between elements | 12 |
| Segmented gap between items | 2 |
| Container shape | large (16) |
| Item shape, rest | extra small (4) (m3 text: 4 inner, 16 outer corners in a group) |
| Item shape, hovered | medium (12) |
| Item shape, pressed / focused / dragged | large (16) |
| Item shape, selected (all states) | large (16) |
| Item shape, disabled | extra small (4) |
| Leading icon | 20 (baseline 24) |
| Trailing icon | 20 (baseline 24) |
| Leading avatar | 40, full, label Title medium |
| Leading image | 56 x 56, small (8) in expressive (none in baseline) |
| Leading video | 100 x 56 small, 114 x 64 large, small (8) |
| Label / supporting / overline / trailing text | Body large / Body medium / Label small / Label small |
| Divider | 16 leading, 16 trailing, 0 above and below |
| Dragged elevation | Level4 (dp not in sources) |

- Selected item colors in Compose: secondary container with on-secondary-container. The m3 color list also names primary container and on-primary-container, which I cannot map to a part of the item from the text. [compose: ListTokens.kt], [m3: lists/specs]
- Heights: "the tallest element within a list item determines the height: 56, 72 or 88". Label centered, top-aligned at 88 and taller. Target at least 48. [m3: lists/overview, specs]
- Slots: leading, content (largest), trailing. One selection control per item. [m3: lists/specs]

Use: track lists, queue rows, search results. The shape change (4 at rest, 12 on hover, 16 on press or select) is the M3E signature.

### 5.13 Chips

Sources: [m3: components/chips/specs], [compose: ChipsTokens.kt, AssistChipTokens.kt, FilterChipTokens.kt, InputChipTokens.kt, SuggestionChipTokens.kt].

| | Assist | Filter | Input | Suggestion |
|---|---|---|---|---|
| Height | 32 | 32 | 32 | 32 |
| Corner (m3 page, per-type tokens) | 8 | 8 | 8 | 8 |
| Icon | 18 | 18 | 18 | 18 |
| Padding, no icon | 16 | 16 | 16 | 16 |
| Padding with icon | 8 | 8 | 8 | 8 |
| Gap between elements | 8 | 8 | 8 | 8 |
| Outline | 1 | 1 (unselected), 0 (selected) | 1 (unselected), 0 (selected) | 1 |

- Input chip: avatar 24 (full for the avatar, 12 on the m3 page), avatar left padding 4 and right 8, close target at least 48. [m3: chips/specs], [compose: InputChipTokens.kt]
- Conflict: `ChipsTokens.kt` carries a different set: height 32, unselected shape medium (12), selected shape full, pressed shape small (8), icons 18, avatar 24 full, label Label large, unselected outline 1, selected 0. That looks like the M3E shape-morphing chip. The m3 spec page and the per-type token files still say 8. [compose: ChipsTokens.kt vs m3: chips/specs]
- Filter chip colors: selected secondary container with on-secondary-container, unselected outline variant border with on-surface-variant. Assist: on-surface label, outline border, primary icon. Suggestion: outline border, on-surface-variant label. [m3: chips/specs]

Use: Roon's focus chips (input), tag and heart toggles (filter).

### 5.14 Switch

Sources: [m3: components/switch/specs], [compose: SwitchTokens.kt].

| Attribute | Value |
|---|---|
| Track | 52 x 32, outline 2, full |
| Handle, unselected | 16 |
| Handle, selected or with icon | 24 |
| Handle, pressed | 28 |
| State layer | 40 circle |
| Touch target | 48 |
| Icon | 16 |

- Colors: track unselected surface container highest with outline border, selected primary. Handle unselected outline, selected on-primary, icon on-primary-container. Adjacent label is on-surface. [m3: switch/specs]
- Motion: switch is the m3 example for fast spatial (handle) and fast effects (handle color). [m3: how-it-works]

### 5.15 FAB menu

Sources: [m3: components/fab-menu/specs, overview], [compose: FabMenuBaselineTokens.kt].

- 2 to 6 related actions from a FAB. Replaces speed dial and stacked small FABs. Not used with extended FABs. Primary, secondary and tertiary color sets. [m3: fab-menu/overview]
- Close button 56 x 56, full, icon 20. Item height 56, full, icon 24, leading and trailing 24, icon to label 8, between items 4, close button gap 8. Elevation Level3 (dp not in sources). FAB margin 16. [compose: FabMenuBaselineTokens.kt], [m3: fab-menu/specs]
- Items share the medium button measurements. [m3: fab-menu/specs]

DuxRoon has no FAB. Listed only for completeness.

### 5.16 Side sheets

Source: [m3: components/side-sheets/specs]. Compose has no sheet token file in the set.

| | Standard | Modal |
|---|---|---|
| Start and end padding | 24 | 24 (16 with a leading icon) |
| Gap between top elements | 12 | 12 |
| Bottom actions height | 72 | 72 |
| Bottom actions top / bottom padding | 16 / 24 | 16 / 24 |
| Bottom actions alignment | left | left |
| Max width | 400 | 400 |
| Margin when detached | 16 | 16 |
| Container color | surface | surface container low |

- Standard sheet divider color outline variant. Icons and headline on-surface-variant. Modal has a scrim and optional back button. [m3: side-sheets/specs]
- Corner radius of a sheet is not given in the text.

Use: the queue.

### 5.17 Search

Source: [m3: components/search/overview] (overview only, no measurements).

- Search bar and search view are now just "search". Styles: contained (recommended, persistent filled container) or divided. Gaps can separate result groups.
- Motion: "the search bar grows wider when focused". Suggestions or results appear below in a list.
- Elevation lower, no shadow by default. Rounded, tonal surface.
- Heights, paddings, icon sizes: not in sources.

### 5.18 Carousel

Source: [m3: components/carousel/overview] (overview only, no measurements).

- Six layouts: multi-browse, uncontained, uncontained multi-aspect-ratio, hero, center-aligned hero, full-screen.
- Items change size as they scroll, content has a parallax effect, items snap. Dynamic items change shape when scrolled.
- Research: a previewed or squished item signals more content. Participants expected about 10 items in a multi-item carousel.
- Item sizes and corner radii: not in sources.

Use: horizontal album rows on Home. Multi-browse or uncontained fit best. DuxRoon's Roon-style grid does not need the size-changing behaviour, so adopt only snap and a previewed edge item.

## 6. DuxRoon deltas

Column "DMS" says what the code attests (comments in `Ui.qml`, `DmsTheme.cpp`). DMS source itself was not available, so "unknown" means no evidence either way. "Same" means DuxRoon claims to copy DMS and nothing in the code contradicts it.

### 6.1 Tokens (`Ui.qml`, `DmsTheme.cpp`)

| Token | M3E | DuxRoon now | DMS | Action |
|---|---|---|---|---|
| Corner scale | 0, 4, 8, 12, 16, 20, 28, 32, 48, full [m3: corner-radius-scale] | xxs 2, xs 4, s 8, m 12, l 16, lIncreased 20, xl 28, xlIncreased 32, xxl 48 (`cornerFor`) | Same (copied from Shape.js). `xxs` 2 is not an M3 token. No `none`. | `xxs` is DMS-only, keep out of M3-derived widgets. |
| Corner scaling | Fixed values | `radius()` = round(token x shapeScale), or the fixed radius for all tokens when `fixedRadius >= 0` | DMS setting (`radiusStrength / 50`, `fixedRadius / 12`) | DMS deviates on purpose. Values equal M3 only at radiusStrength 50. |
| Full corner | Always pill (half the short side) | `fullRadius()` = half x min(1, shapeScale), or min(half, fixedRadius) | DMS setting | DMS deviates. With radiusStrength below 50, "full" stops being a pill. |
| Font sizes | 11, 12, 14, 16, 22, 24, 28, 32, 36, 45, 57 [compose: TypeScaleTokens.kt] | 12, 14, 16, 20, 28, 36, 57 x fontScale | Copied from Style.qml | `fontSizeXLarge` 20 is not on the scale (nearest title large 22 or title medium 16). Others map: 12 body small or label medium, 14 body medium or label large, 16 body large or title medium, 28 headline medium, 36 display small, 57 display large. No 11, 24, 32, 45 token. |
| Line height, tracking | Per style (section 4.1) | None. Text uses font default metrics. | n/a | Add line height and tracking per style, at least for body and label. |
| Weights | Regular, Medium, Bold names (numbers not in sources). Emphasized: Medium for display/headline/title L/body, Bold for title M/S and label | `fontWeightMedium` = base + 100, `fontWeightBold` = base + 300, capped at 1000 | Same | Fine if base is 400 (Medium 500, Bold 700). Emphasized label styles are Bold, so button labels at +100 are baseline Label large, not emphasized. Decide per button. |
| Typeface slots | Brand for display/headline/title large, Plain otherwise | `displayFontFamily` (DM Serif Display) only on `PageHeader` and the sidebar wordmark | Same (DMS typography json) | Compatible. Roon's serif titles map to the brand slot. |
| Icon sizes | 16 (switch), 18 (chips), 20 (buttons XS/S, menu, list), 24, 32 (L), 40 (XL) | 16, 20, 24, 32 | Same | Add 18 for chips (chip uses 18 inline). Chip, switch and split button also use sizes outside this set. |
| Button heights | 32, 40, 56, 96, 136 | `buttonHeightXS/S/M` = 32, 40, 56 | Same | Add L and XL if used. |
| Durations | Effects 150/200/300, spatial 350/500/650 (web table). Legacy short/medium/long steps | 75, 150, 250, 500 ("base 250 ms like DMS") | DMS base 250 | None of the four are M3 values. Replace with fast/default/slow effects and spatial. |
| `curveStandard` [0.2,0,0,1] | Legacy standard and emphasized easing | Used for radius morphs, rotation | unknown | Corner radius is spatial. Use fast spatial [0.42,1.67,0.21,0.90] at 350 ms. |
| `curveEmphasizedDecel` [0.05,0.7,0.1,1] | Legacy emphasized decelerate | Menu and popup scale-in at 250 ms | unknown | Valid legacy token. For M3E use default spatial or fast spatial. |
| `curveExpressiveFastSpatial` | [0.42,1.67,0.21,0.90] at 350 ms | Correct curve, used at `longDuration` 250 ms (switch thumb, cover hover scale) | unknown | Duration is 100 ms short. Use 350. |
| `curveExpressiveEffects` | Default effects [0.34,0.80,0.34,1.00] at 200 ms. Fast effects [0.31,0.94,0.34,1.00] at 150 ms | Default-effects curve used at `mediumDuration` 150 ms (state layer fade) | unknown | State layers are small, so fast effects. Use the fast curve at 150, or the default curve at 200. |
| Missing curves | default and slow spatial, slow effects | None | n/a | Add [0.38,1.21,0.22,1.00]/500, [0.39,1.29,0.35,0.98]/650, [0.34,0.88,0.34,1.00]/300. |
| `hoverOpacity` | 0.08 | 0.08 | Same | OK. |
| `pressOpacity` | 0.10 | 0.12 | Same | Change to 0.10. |
| Focus layer | 0.10 | None | unknown | Add focus state for keyboard use. |
| `selectedOpacity` | Not an M3 value. Selection is by container color and shape. | 0.15 (`StateLayer.selected`) | unknown | Drop, or keep only for rows without a selected container. |
| `sidebarWidth` | Expanded rail 220 to 360 | 248 | n/a | Within range. |
| Side sheet width | max 400 | `QueueSheet` min(420, 0.9 x parent) | n/a | Over by 20. |

### 6.2 Widgets

| Widget | M3E | DuxRoon now | DMS | Action |
|---|---|---|---|---|
| `StateLayer` | Fast effects fade, 8 / 10 / 10 | Opacity 0.08 hover, 0.12 press, 0.15 selected, 150 ms with the default-effects curve. Layer radius follows parent radius. | unknown | See 6.1. The radius follow is right, since pressed buttons morph. |
| `DButton` | S 40 high, padding 16 (24 not recommended), icon 20, gap 8, pill rest, pressed 8 (S), 12 (M), 16 (L/XL) [5.2] | Height from `buttonHeight` (32, 40, 56). Padding 12 at XS and 16 otherwise. Icon 20 always. Gap 8. Rest full, pressed via `buttonRadius`: 8 at height <= 40, 12 at <= 56, 16 above. Radius animates 150 ms with `curveStandard`. | The comment says "M corner when pressed". `buttonRadius` returns small (8) at <= 40. | Pressed values already match M3E. Fix the comment. XS padding 12 should be 16. Icon at M should be 24. Radius animation should be fast spatial 350 ms. No `elevated` variant (M3 has it), no toggle (selected) mode, no square shape, no disabled look, no focus state. Outlined border 1 matches. |
| `DButton` colors | Filled primary/on primary, tonal secondary container, outlined outline variant 1, text primary | Same four. `contentColor` for outlined and text is primary. | Same | Outlined content should be on-surface-variant. Text is primary, which is right. |
| `DIconButton` | S 40 (24 icon), XS 32 (20), M 56 (24), pressed morph, toggle swaps shape and container color | Default 40, icon 24, any `buttonSize`. Round rest, pressed per `buttonRadius`. `checkable` only swaps the glyph to filled and tints standard to primary. | Same | Add outlined variant, narrow and wide widths, toggle container color (unselected surface container, selected primary or secondary) and shape swap on select. Footer's 48 with icon 28 and sidebar's 36 and 32 sizes are not M3E sizes (XS 32, S 40). Disabled container should be on-surface 10%, not 12%. Disabled content 38% is right. |
| `DSplitButton` | Height S 40. Leading padding 16 / 12. Gap 2. Trailing 13 + 22 + 13 = 48 wide. Inner corner 4 rest, 12 hover and press, 50% when the menu is open. Chevron rotates. | Height 40. Leading padding 16 / 16. Gap 2. Trailing width 44, icon 20. Inner corner xs 4 rest, s 8 pressed or open, no hover change. Chevron rotates 180 at 150 ms. `topRightRadius: menu.visible ? height / 2 : height / 2` has the same value on both sides. | Same | Trailing width 48, icon 22. Pressed and hover inner corner 12 (token m). Open state inner corner should be full (50%). Remove the dead ternary. Leading trailing padding 12. Optical center offset -1. |
| `DSlider` | XS track 16, handle 44 x 4 (2 when pressed or focused), gap 6, stop indicator 4 with 6 inset, value indicator 48 x 44 | Track 16 default (6 in the footer). Handle height = track + 16 (32 at XS). Gap 4. Inner corner 2. No pressed width change, no stop indicator, no value indicator, no inset icon, no focus or hover state. | Comment: "as DMS draws it". DMS values unknown. | Handle 44 at XS and S, 52 at M. Gap 6. Pressed handle width 2. Footer track 6 is not an M3E size (min 16). Decide if the Roon-style thin seek bar is a deliberate exception. The 2 inner corner is not in the supplied tokens. Add the value indicator for the volume slider. |
| `DToggle` | 52 x 32, outline 2, handle 16 unselected, 24 selected, 28 pressed, 40 state layer, 48 target. Handle motion fast spatial. | 52 x 32, border 2, handle 16 / 24 (matches), no pressed size, no state layer, widget is 32 high. Handle `x` uses the fast-spatial curve at 250 ms, `width` 150 ms with `curveStandard`. Check icon 16 on selected only. | unknown | Add pressed 28. Add the 40 hover/press circle and a 48 hit area. Use 350 ms for x. Colors match the m3 switch page (surface container highest, outline, primary, on primary). |
| `DChip` | Height 32, corner 8 (or 12 unselected / full selected per `ChipsTokens`), icon 18, padding 16 (8 with icon), gap 8 | Height 32, corner s 8, icon 18. Text padding 12 (spacingM) each side, 8 for icon-only. Colors match filter chip (secondary container selected, outline variant border). Input chip shows a close icon. | unknown | Text padding 12 should be 16, and 8 on the icon side. Decide between the 8 spec and the `ChipsTokens` morph (12 rest, full selected, 8 pressed). Close target should be 48. |
| `DMenu` | Vertical menu: container 16, surface container low, item 44, item corner 4 (first/last 12), padding 16, icon 20, gap 12, group padding 4. Baseline: corner 4, item 48. | Container surface container, corner m 12, 1 border outline variant at 50%, padding 4. Item 44, corner s 8, padding 12, icon 20, gap 12. Separator row 9 high. Scale-in 0.92 to 1 at 250 ms with emphasized decelerate, fade 150 ms, fade out 75 ms. | Comment: "like DMS's dropdowns". Values unknown. | Item height and icon match. Container corner 12 vs 16. Container color is one step up from the standard menu. Border has no M3 equivalent (M3 uses elevation level 2). Item corner 8 vs 4/12. Padding 12 vs 16. No selected state (tertiary container), no vibrant variant, no gap-based grouping (2 gap), no focus indicator (secondary), no trailing text. Motion should use spatial and effects springs. |
| `DIcon` | Filled glyph for selected, outlined for unselected | `filled` flag, weight 400 or 500, GRAD -25 in dark, opsz 24. Buttons draw their icons filled always. | Same (comment: axes "DMS's DIcon uses") | Filled-at-rest icons in buttons are not an M3 rule either way. Toggle behaviour is right. |
| `StyledText` | Body medium 14 / 20, tracking 0.25 | 14 x fontScale, no line height or tracking | Same | See 6.1. |
| `PageHeader` | Display large 57 / 64, tracking -0.25, Brand font | 57 x fontScale, `displayFontFamily`, no line height or tracking | Same | Matches size. Add 64 line height and -0.25 tracking. |
| `AlbumCell` / `CoverArt` | Cards and carousel specs not in sources. List leading image uses small (8). Optical roundness rule for nested shapes. | Cover radius m 12, hover scale 1.02 at 250 ms fast-spatial curve, play button S filled icon button, 8 margin. Circle for artists. | unknown | Hover scale duration to 350. Play button is a valid S icon button. Corner is a product choice, the sources have no value for album art. |
| `Sidebar` / `SidebarItem` | Expanded rail: item indicator 56 high, icon 24, icon to label 8, leading 16, label Label large, active secondary container, label on-secondary-container. Container surface. | Item 40 high, pill, icon 20, gap 12, leading 16, 14 px text, medium weight when active. Active secondary container with on-secondary-container. Container surface container low. Section labels 12 px uppercase, tracking 0.6. | unknown | Active colors match. Height 40 vs 56 and icon 20 vs 24 are density choices. Sidebar background is not surface. State layer on-surface vs on-secondary-container. Section label tracking 0.6 vs label medium 0.5, and size 12 matches label medium. |
| `QueueSheet` | Side sheet: padding 24, top gap 12, max 400, container surface (standard) or surface container low (modal), detached margin 16 | Width min(420, 0.9 x parent), surface container low, radius l on the leading corners, rows 60 or 88 with radius m, art radius xs | unknown | Width cap 400. Row heights are not list tokens (56, 72, 88). Row corner 12 resembles list hover. Rest corner would be 4 with 2 gaps in segmented style. |
| `VolumePopup`, `ZonePicker` | Popups are not covered by the downloaded pages (menus 16, dialogs not given) | Container surface container high, radius l 16, 1 border, padding 16 (volume) or 8 (zone picker) | unknown | No M3E value to compare. Keep corners on the scale. |
| `TopBar` | Toolbars and app bars: 64 high (toolbar) | 64 high, icon buttons 40 | unknown | Matches toolbar height. App bar specs were not downloaded. |
| `Footer` | Docked toolbar: 64 high, 16 side padding, surface container, items min 4 max 32 apart | 88 high, 1 px divider, mixed layout | unknown | Different component (a player bar). Touch targets use 48 icon button with 28 icon (not an M3E size). |
| Progress, loading | Wavy and flat progress, loading indicator [5.7, 5.8] | None implemented | n/a | Add when needed. |

### 6.3 Priorities

1. Motion: swap `curveStandard` and the fixed durations for the spring set (2.3). Corner morphs, switch handle and cover hover should run at 350 ms on the fast-spatial curve, state layers at 150 ms on fast effects.
2. `pressOpacity` 0.12 to 0.10, add a 0.10 focus layer.
3. Slider: handle 44, gap 6, pressed handle width 2, stop indicator, value indicator. Decide on the 6 px footer track.
4. Split button: trailing 48 / icon 22, inner corner 12 on hover and press, full when open.
5. Toggle: pressed handle 28, 40 state layer circle.
6. Icon button: toggle container color and shape swap, outlined variant, narrow and wide widths.
7. Menu: container corner and color, selected state, item corners and padding.
8. List rows: shape morph (4 rest, 12 hover, 16 press and select), 2 gap, heights 56 / 72 / 88.
9. Type: add line height and tracking per style, resolve `fontSizeXLarge` 20.
10. Fix the `DButton` comment ("M corner" is actually small at S).

## 7. Open questions (no source answers)

- Pressed width change in a standard button group.
- Numeric font weights, elevation level dp values, shape library names.
- Which motion scheme DMS itself uses.
- M3E expanded nav rail item indicator shape.
- Search and carousel dimensions.
- Whether `SegmentedMenuTokens.Item` (44) is the item height.
- Slider track shape (8/8/12/16/28 on the page vs full in Compose).
- Chip corner: 8 (page) vs 12 / full / 8 (`ChipsTokens`).
