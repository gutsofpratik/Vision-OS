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

# Percent-encode a path/host for the OSC 7 file:// URL
# (security batch656, see the bash integration): a directory
# name carrying BEL/ESC printed raw terminated the OSC 7
# early and injected the rest as terminal escape sequences
# at every prompt. Unreserved bytes and '/' stay literal.
function __glass_terminal_encode
    for b in (printf %s $argv[1] | od -An -tu1 | string match -ra '[0-9]+')
        if test $b -eq 45 -o $b -eq 46 -o $b -eq 47 -o $b -eq 95 -o $b -eq 126
            or test $b -ge 48 -a $b -le 57
            or test $b -ge 65 -a $b -le 90
            or test $b -ge 97 -a $b -le 122
            printf '%s' (printf '\\x%02x' $b)
        else
            printf '%%%02X' $b
        end
    end
end

function __glass_terminal_prompt --on-event fish_prompt
    printf '\033]133;A\a'
    printf '\033]7;file://%s%s\a' \
        (__glass_terminal_encode (hostname)) \
        (__glass_terminal_encode $PWD)
end
function __glass_terminal_preexec --on-event fish_preexec
    printf '\033]133;C\a'
end
function __glass_terminal_postexec --on-event fish_postexec
    printf '\033]133;D;%s\a' $status
end
