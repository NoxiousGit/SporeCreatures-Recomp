package org.sporecreatures.recomp;

/** Pure Java resolver, independent of Android's locale provider. */
public final class LanguageTest {
    private static void expect(String actual, String expected) {
        if (!expected.equals(actual)) throw new AssertionError(actual+" != "+expected);
    }
    public static void main(String[] args) {
        java.util.Locale initial = java.util.Locale.getDefault();
        try {
            for (String tag : new String[]{"en-US","fr-CA","de-AT","es-MX","it-IT","ja-JP","pt-BR"}) {
                java.util.Locale locale = java.util.Locale.forLanguageTag(tag);
                java.util.Locale.setDefault(locale);
                for (LauncherText label : LauncherText.values()) {
                    String value = label.text();
                    if (value.isBlank() || value.contains("\ufffd")) throw new AssertionError(label);
                    if (value.contains("%s") != label.forLocale(java.util.Locale.US).contains("%s"))
                        throw new AssertionError(label);
                    if (tag.equals("pt-BR")) expect(value,label.forLocale(java.util.Locale.US));
                }
                if (LauncherText.languageNames().length != GameLanguage.CODES.length)
                    throw new AssertionError("Language list");
                expect(GameLanguage.resolve(1,locale.getLanguage()),"fr");
            }
        } finally {
            java.util.Locale.setDefault(initial);
        }
        for (String code : new String[]{"fr","en","de","it","es","ja"}) {
            expect(GameLanguage.resolve(GameLanguage.index(code),"pt","de","fr"),code);
            expect(GameLanguage.resolve(0,"pt",code,"fr"),code);
        }
        expect(GameLanguage.resolve(0,"nl","pt"),"en");
        expect(GameLanguage.resolve(0),"en");
        if (GameLanguage.index(null)!=-1 || GameLanguage.index("xx")!=-1 || GameLanguage.index("auto")!=0)
            throw new AssertionError("Invalid selector");
        System.out.println("6 choices, 6 automatic selections, 2 fallbacks and 3 selector checks passed.");
    }
}
