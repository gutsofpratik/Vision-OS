# Glass Terminal shell integration for fish — OSC 133 prompt marks
# (jump between prompts with Ctrl+Shift+Up/Down, last exit status
# in the capsule) plus OSC 7 cwd reports (tab title / new-tab cwd).
#
# Enable by adding to ~/.config/fish/config.fish:
#   if test "$TERM_PROGRAM" = GlassTerminal
#       source /path/to/glass-terminal/shell-integration/glass-terminal.fish
#   end
# (fish >= 3.6 already emits OSC 133 marks itself; sourcing this
# there only adds the OSC 7 cwd report — the duplicate marks land
# on the same line and the terminal de-duplicates them.)
if set -q _glass_terminal_integration
    exit 0
end
set -g _glass_terminal_integration 1

function __glass_terminal_prompt --on-event fish_prompt
    printf '\033]133;A\a'
    printf '\033]7;file://%s%s\a' (hostname) $PWD
end
function __glass_terminal_preexec --on-event fish_preexec
    printf '\033]133;C\a'
end
function __glass_terminal_postexec --on-event fish_postexec
    printf '\033]133;D;%s\a' $status
end
