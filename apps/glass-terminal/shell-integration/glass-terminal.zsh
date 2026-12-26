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
# Percent-encode a path/host for the OSC 7 file:// URL
# (security batch656, see the bash integration): a directory
# name carrying BEL/ESC printed raw terminated the OSC 7
# early and injected the rest as terminal escape sequences
# at every prompt. Unreserved bytes and '/' stay literal.
__glass_terminal_encode() {
    emulate -L zsh
    setopt nomultibyte
    local s=$1 i c
    for ((i = 1; i <= ${#s}; i++)); do
        c=${s[i]}
        case $c in
            [a-zA-Z0-9/._~-]) printf %s "$c" ;;
            *) printf '%%%02X' "'$c" ;;
        esac
    done
}
__glass_terminal_precmd() {
    local exit_code=$?
    # D: previous command finished, with its exit status; then
    # OSC 7 cwd, then A: prompt starts here.
    printf '\033]133;D;%s\a' "$exit_code"
    printf '\033]7;file://%s%s\a' \
        "$(__glass_terminal_encode "${HOST:-localhost}")" \
        "$(__glass_terminal_encode "$PWD")"
    printf '\033]133;A\a'
}
__glass_terminal_preexec() {
    printf '\033]133;C\a' # command output starts
}
add-zsh-hook precmd __glass_terminal_precmd
add-zsh-hook preexec __glass_terminal_preexec
# B: prompt ends / input starts, zero-width for zsh's prompt math.
PS1=$'%{\033]133;B\a%}'"$PS1"
