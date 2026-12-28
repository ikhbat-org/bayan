class DiagnosticCodes {
    public static readonly DiagnosticDescriptor KeywordOrder = Error("BYN1822", "`{0}` is an input form; write `{1}`");
    public static readonly DiagnosticDescriptor TypeNameOrder = Error("BYN1821", "`{0}` is an input form; write `{1}`");
    public static readonly DiagnosticDescriptor OneLine = Error("BYN1105", "`{0}` declares its cases on one line");
    public static readonly DiagnosticDescriptor ContextInput = Error("BYN6802", "`context (…) {{ }}` is now `provide … {{ }}`");
}
