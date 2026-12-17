-- whistle-dictate voice dictation (local Whisper via Cactus Whistle)
-- Add this to your ~/.config/hypr/bindings.lua

if o.cmd_present("whistle-dictate") then
  o.bind("SUPER + H", "Voice Dictation", "whistle-dictate")
end