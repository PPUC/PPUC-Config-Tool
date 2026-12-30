-- Hello World: the button switches the LED on and off.
local BUTTON = 1
local LED = 1

local on = false

function ppuc.onSwitchChanged(number, state)
  if number == BUTTON and state == 1 then
    on = not on
    ppuc.setLamp(LED, on)
    print(on and "Hello World!" or "Good bye!")
  end
end
