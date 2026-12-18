# Glass Terminal shell integration for zsh — OSC 133 prompt marks
# (jump between prompts with Ctrl+Shift+Up/Down, last exit status
# in the capsule) plus OSC 7 cwd reports (tab title / new-tab cwd).
#
# Enable by adding to ~/.zshrc:
#   [[ $TERM_PROGRAM == GlassTerminal ]] && \
#     source /path/to/glass-terminal/shell-integration/glass-terminal.zsh
[[ -n ${_glass_terminal_integration:-} ]] && return 0
typeset -g _glass_terminal_integration=1

autoload -Uz add-zsh-hook
__glass_terminal_precmd() {
    local exit_code=$?
    # D: previous command finished, with its exit status; then
    # OSC 7 cwd, then A: prompt starts here.
    printf '\033]133;D;%s\a' "$exit_code"
    printf '\033]7;file://%s%s\a' "${HOST:-localhost}" "$PWD"
    printf '\033]133;A\a'
}
__glass_terminal_preexec() {
    printf '\033]133;C\a' # command output starts
}
add-zsh-hook precmd __glass_terminal_precmd
add-zsh-hook preexec __glass_terminal_preexec
# B: prompt ends / input starts, zero-width for zsh's prompt math.
PS1=$'%{\033]133;B\a%}'"$PS1"
