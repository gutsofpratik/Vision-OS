# Glass Terminal shell integration for bash — OSC 133 prompt marks
# (jump between prompts with Ctrl+Shift+Up/Down, last exit status
# in the capsule) plus OSC 7 cwd reports (tab title / new-tab cwd).
#
# Enable by adding to ~/.bashrc:
#   [ "$TERM_PROGRAM" = GlassTerminal ] && \
#     source /path/to/glass-terminal/shell-integration/glass-terminal.bash
# Harmless in other terminals, but the guard keeps their prompts
# untouched. Requires bash 4.4+ for PS0 (command-start mark);
# without it A/B/D still work.
[[ -n ${_glass_terminal_integration:-} ]] && return 0
_glass_terminal_integration=1

# Percent-encode a path/host for the OSC 7 file:// URL
# (security batch656): $PWD is attacker-chosen when the user
# cd's into an extracted/cloned directory, and a name carrying
# BEL/ESC printed raw terminated the OSC 7 early and injected
# the rest as terminal escape sequences (title, marks, ...) at
# every prompt; space/#/% also broke the URL. Unreserved bytes
# and '/' stay literal, everything else is %XX per byte.
__glass_terminal_encode() {
    local LC_ALL=C s=$1 i c
    for ((i = 0; i < ${#s}; i++)); do
        c=${s:i:1}
        case $c in
            [a-zA-Z0-9/._~-]) printf %s "$c" ;;
            *) printf '%%%02X' "'$c" ;;
        esac
    done
}

__glass_terminal_prompt() {
    local exit_code=$?
    # D: previous command finished, with its exit status. Emitted
    # first so the status is the command's, not this function's.
    printf '\033]133;D;%s\a' "$exit_code"
    # OSC 7: current directory as a file:// URL.
    printf '\033]7;file://%s%s\a' \
        "$(__glass_terminal_encode "${HOSTNAME:-localhost}")" \
        "$(__glass_terminal_encode "$PWD")"
    # A: prompt starts here (the prompt itself is printed next).
    printf '\033]133;A\a'
}
# Append, never replace, an existing PROMPT_COMMAND (string or array).
if [[ $(declare -p PROMPT_COMMAND 2>/dev/null) == declare\ -a* ]]; then
    PROMPT_COMMAND+=(__glass_terminal_prompt)
elif [[ -n ${PROMPT_COMMAND:-} ]]; then
    PROMPT_COMMAND="$PROMPT_COMMAND;__glass_terminal_prompt"
else
    PROMPT_COMMAND=__glass_terminal_prompt
fi
# B: prompt ends / input starts — wrapped so bash counts it as
# zero-width. C: command output starts (PS0 runs after Enter).
PS1='\[\033]133;B\a\]'"$PS1"
PS0=$'\033]133;C\a'"${PS0:-}"
