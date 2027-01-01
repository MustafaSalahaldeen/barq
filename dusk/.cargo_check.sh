# short errors, one line each
cargo check --target x86_64-pc-windows-gnu --message-format short "$@" 2>&1 | grep -E "error|warning: unused (import|var)" | grep -v "workspace dep" | head -${N:-60}
