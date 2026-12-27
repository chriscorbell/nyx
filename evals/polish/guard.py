"""The meaning check: decides whether a rewrite is safe to paste. When it isn't, the simpler text is pasted.

It never sees the wanted answer, only the text before and after the rewrite, so the app can do the same thing.
This is the prototype for the Blood version. It reads word by word and needs no model.
"""
import re

FUNCTION_WORDS = set("""
a an the this that these those i you he she it we they me him her us them my your his its our their mine yours
and or but so because since if then than as at by for from in into of off on onto out over to up with about around
am is are was were be been being do does did done have has had having will would can could should may shall
there here it's who whom which what when where why how
also just too very really well okay ok yeah oh
""".split())
FILLERS = set("um umm uh uhh erm er ah eh hmm like you know so well okay ok yeah basically honestly actually right i mean".split())
NEGATIONS = set("not no never none nobody nothing nowhere neither nor cannot without unless hardly barely".split())
HEDGES = set("maybe perhaps might possibly probably roughly almost nearly".split())
SPOKEN_FORMAT = set("bullet point number step new line paragraph subject one two three four five six seven eight nine ten first second third fourth fifth next finally".split())
# Signs that the speaker took something back. A plain "no" counts only on its own ("no, eight"), not in "no errors".
CUES = re.compile(r"\b(?:no,? wait|wait,? no|scratch that|i mean|sorry|make that|actually(?:,? no)?|forget (?:that|the|it)|or rather|no(?=,))(?:\b|(?<=,))", re.I)
JOINS = set("or and to then plus".split())
UNITS = "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty".split()
NUMBER_WORDS = {w: str(n) for n, w in enumerate(UNITS)}
TENS = {w: n for n, w in zip(range(20, 100, 10), "twenty thirty forty fifty sixty seventy eighty ninety".split())}
# Words a rewrite may turn into a sign: "twenty dollars" becomes "$20".
SIGNS = {"dollar": "$", "dollars": "$", "percent": "%", "euro": "€", "euros": "€", "pound": "£", "pounds": "£", "degree": "°", "degrees": "°"}
IRREGULAR = {
    "saw": "see", "seen": "see", "came": "come", "went": "go", "gone": "go", "going": "go", "goes": "go", "sent": "send", "took": "take", "taken": "take",
    "gave": "give", "given": "give", "ran": "run", "wrote": "write", "written": "write", "said": "say", "told": "tell",
    "got": "get", "gotten": "get", "made": "make", "knew": "know", "known": "know", "thought": "think", "left": "leave",
    "much": "many", "any": "some", "no": "some", "doctor": "dr", "better": "good", "best": "good", "worse": "bad", "broke": "break",
}


def tokens(text):
    text = text.replace("\u2019", "'").lower()
    text = re.sub(r"(?m)^\s*(?:\d+[.)]|[-*•])\s+", "", text)
    text = re.sub(r"(?<=\d),(?=\d{3})", "", text)
    text = re.sub(r"(\d) ?(?:st|nd|rd|th)\b", r"\1", text)
    return re.findall(r"\d+(?:[.:]\d+)*|[^\W\d_]+(?:'[^\W\d_]+)?", text)


def stem(word):
    word = IRREGULAR.get(word, word)
    word = re.sub(r"'(s|re|ve|ll|d|m)$", "", word)
    for end in ("ing", "ied", "ies", "ed", "es", "s", "ly"):
        if word.endswith(end) and len(word) - len(end) >= 3:
            return word[: -len(end)].rstrip("ey")
    return word.rstrip("ey") if len(word) > 3 else word


def number_set(toks):
    found, last = set(), ""
    for t in toks:
        if t[0].isdigit():
            found.add(re.sub(r"[.:]00$", "", t).replace(":", "."))
        elif last in TENS and t in UNITS[1:10]:
            found.discard(str(TENS[last]))
            found.add(str(TENS[last] + int(NUMBER_WORDS[t])))
        elif t in TENS or t in NUMBER_WORDS:
            found.add(str(TENS.get(t) or NUMBER_WORDS[t]))
        last = t
    return found


def negations(text):
    """How many times something is negated. "Don't want no help" counts once, and the "no" in "no, eight" doesn't count."""
    count, last = 0, -9
    for i, t in enumerate(tokens(CUES.sub(" ", text))):
        if t in NEGATIONS or t.endswith("n't"):
            count += i - last > 2
            last = i
    return count


def content(toks):
    return [t for t in toks if t not in FUNCTION_WORDS and not t.endswith("n't") and not t[0].isdigit() and t not in NUMBER_WORDS and t not in TENS and t not in NEGATIONS]


def names(text):
    """Capitalized words that don't start a sentence, which is the best sign of a name without a model."""
    return {m.group(1).lower() for m in re.finditer(r"(?<=[a-z,] )([A-Z][a-z]+)", text) if m.group(1) != "I"}


def check(before, after, raw=""):
    """Returns the reasons a rewrite looks unsafe. Empty means it's safe to paste.

    Pass the raw transcript too when `before` has already been cleaned: the cleanup can remove the "I mean" that
    explains why some words are gone.
    """
    # "The steps are, 1. Unplug the router" already holds list markers, which a real list turns into layout.
    has_list = re.search(r"(?m)^\s*(?:\d+[.)]|[-*•])\s", after)
    if has_list:
        before = re.sub(r"\b\d{1,2}\. (?=[A-Z])", "", before)
    a, b = tokens(before), tokens(after)
    if not b:
        return ["empty"]
    if b == a:
        return []
    why = []
    corrected = bool(CUES.search(before) or CUES.search(raw))
    a_joined, b_joined = "".join(a), "".join(b)
    a_stems, b_stems = {stem(t) for t in a}, {stem(t) for t in b}

    list_marks = {str(n) for n in range(1, 11)} if has_list or set(a) & SPOKEN_FORMAT else set()
    extra = number_set(b) - number_set(a)
    if extra:
        why.append(f"new number {sorted(extra)}")
    gone = number_set(a) - number_set(b)
    if gone - list_marks and not corrected:
        why.append(f"lost number {sorted(gone)}")

    was, now = negations(before), negations(after)
    if now > was or (now < was and (not corrected or now == 0)):
        why.append(f"negations {was} -> {now}")

    # "Blue, no, green" must not turn into "blue or green".
    joins = [t for t in b if t in JOINS and t not in a]
    if corrected and joins:
        why.append(f"joined a correction with {joins[0]}")

    lost_names = {n for n in names(before) if stem(n) not in b_stems and n not in b_joined}
    if lost_names and not corrected:
        why.append(f"lost name {sorted(lost_names)}")
    if any(h in a and h not in b for h in HEDGES) and not corrected:
        why.append("hedge lost")

    added = [t for t in content(b) if stem(t) not in a_stems and t not in a_joined]
    if added:
        why.append(f"added {added}")
    optional = FILLERS | SPOKEN_FORMAT
    lost = [t for t in content(a) if stem(t) not in b_stems and t not in b_joined and t not in optional and t not in HEDGES and SIGNS.get(t, "\n\n\n") not in after]
    total = max(1, len(content(a)))
    if lost and (len(lost) / total > .5 if corrected else True):
        why.append(f"dropped {lost}")
    if len(b) < (.25 if corrected else .4) * len(a) and len(a) > 6:
        why.append("much shorter")
    return why
