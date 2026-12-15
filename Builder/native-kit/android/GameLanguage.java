package org.sporecreatures.recomp;

/** Language codes compared by Core_GetSystemLanguage. */
final class GameLanguage {
    static final String[] LABELS = {"Automatique","Français","English","Deutsch","Español","Italiano","日本語"};
    static final String[] CODES = {"auto","fr","en","de","es","it","ja"};

    static int index(String code) {
        for (int i=0;i<CODES.length;i++) if (CODES[i].equals(code)) return i;
        return -1;
    }

    static String resolve(int choice, String... system) {
        if (choice > 0 && choice < CODES.length) return CODES[choice];
        for (String code : system) if (index(code) > 0) return code;
        return "en";
    }
}
