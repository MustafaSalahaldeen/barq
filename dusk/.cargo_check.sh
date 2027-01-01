cargo check --target x86_64-pc-windows-gnu "$@" 2>&1 | grep -E "^(error|warning)" -A7 | head -${N:-140}
