/*
 * The keymap tail listener (keymap_tail.c) must be called after the ZMK keymap listener.
 * Listeners are called in the order of their subscriptions in the .event_subscription section,
 * which is the link order. Fail the build if the order is not what the tail listener relies on.
 */
ASSERT(zmk_event_sub_keymap_tailzmk_position_state_changed >
       zmk_event_sub_keymapzmk_position_state_changed,
       "keymap tail: the tail listener must be linked after the ZMK keymap listener")
