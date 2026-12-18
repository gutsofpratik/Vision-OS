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

__glass_terminal_prompt() {
    local exit_code=$?
    # D: previous command finished, with its exit status. Emitted
    # first so the status is the command's, not this function's.
    printf '\033]133;D;%s\a' "$exit_code"
    # OSC 7: current directory as a file:// URL.
    printf '\033]7;file://%s%s\a' "${HOSTNAME:-localhost}" "$PWD"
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
