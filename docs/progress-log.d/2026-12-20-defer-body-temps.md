## 2026-12-20: defer-body temporaries (Q1414)

The ownership verifier found that a `defer` body never released its statement temporaries: cleanup bodies are lowered at `unwinding > 0`, which turned temporaries off. `lowerOutside` now gives the body its own scope, so its temporaries are released within the body and never registered on the scopes being unwound. Fix by Neon; new case `run/defer-body-temps`.
