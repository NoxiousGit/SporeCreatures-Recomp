package org.sporecreatures.recomp;

/** Pure Java resolver, independent of Android's locale provider. */
public final class LanguageTest {
    private static void expect(String actual, String expected) {
        if (!expected.equals(actual)) throw new AssertionError(actual+" != "+expected);
    }
    public static void main(String[] args) {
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
