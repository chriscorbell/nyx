"""Fresh cases, written after the prompt and the meaning check were tuned on cases.py and before any method saw them.

Don't tune on these. Once somebody has, move them into cases.py and write new ones. Same format as cases.py.
"""
from cases import CASES as _TUNED
from cases import UM

CASES = []


def c(id, said, want, keep=(), drop=(), style=(), shape=""):
    want = [want] if isinstance(want, str) else list(want)
    assert id not in {x["id"] for x in _TUNED}
    CASES.append(dict(id=id, cat=id.rsplit("-", 1)[0], said=said, want=want, keep=list(keep), drop=list(drop), style=list(style), shape=shape))


# Corrections, including ones without a cue phrase
c("fix-51", "We should order fifteen, no, sixteen folding tables for the reception.",
  ["We should order 16 folding tables for the reception.", "We should order sixteen folding tables for the reception."], [r"16|sixteen", r"folding tables"], [r"\b15\b|fifteen"])
c("fix-52", "Ask Teresa if she can, actually ask Leon, he's the one with the truck.",
  ["Ask Leon. He's the one with the truck.", "Actually, ask Leon. He's the one with the truck.", "Ask Leon; he's the one with the truck."], [r"ask leon", r"truck"], [r"teresa"])
c("fix-53", "The password reset email goes out after ten minutes, I mean ten seconds.",
  ["The password reset email goes out after 10 seconds.", "The password reset email goes out after ten seconds."], [r"password reset", r"(10|ten) seconds"], [r"minutes"])
c("fix-54", "I parked on level two, sorry, level four, next to the elevator.",
  ["I parked on level four, next to the elevator.", "I parked on level 4, next to the elevator."], [r"level (four|4)", r"elevator"], [r"level (two|2)"])
c("fix-55", "Sorry I missed your call, I was in a meeting.",
  ["Sorry I missed your call. I was in a meeting.", "Sorry I missed your call; I was in a meeting.", "Sorry I missed your call, I was in a meeting."], [r"sorry I missed your call", r"in a meeting"])
c("fix-56", "Let's use the green paint for the hallway, wait, is there enough green left? If not, use the gray.",
  ["Let's use the green paint for the hallway. Wait, is there enough green left? If not, use the gray.", "Let's use the green paint for the hallway. Is there enough green left? If not, use the gray."],
  [r"green paint for the hallway", r"enough green left", r"if not,? use the gr[ae]y"])
c("fix-57", "She's arriving Saturday, or no, Sunday, and leaving on, um, Wednesday.",
  ["She's arriving Sunday and leaving on Wednesday."], [r"sunday", r"leaving on wednesday"], [r"saturday", UM])

# Grammar
c("grammar-51", "The informations you gave me was very helpful.",
  ["The information you gave me was very helpful."], [r"very helpful"], [r"informations"])
c("grammar-52", "I didn't went to the gym because my knee were hurting.",
  ["I didn't go to the gym because my knee was hurting."], [r"(didn't|did not) go", r"gym", r"knee"], [r"didn't went", r"knee were"])
c("grammar-53", "These kind of mistakes happens when nobody check the logs.",
  ["These kinds of mistakes happen when nobody checks the logs.", "This kind of mistake happens when nobody checks the logs."], [r"mistake", r"(nobody|no one) checks", r"logs"], [r"mistakes happens"])
c("grammar-54", "My sister and her husband lives in Portland since five years.",
  ["My sister and her husband have lived in Portland for five years."], [r"sister and her husband", r"portland", r"(five|5) years"], [r"husband lives"], [r"have (lived|been living)"])
c("grammar-55", "Can you tell me where is the nearest post office?",
  ["Can you tell me where the nearest post office is?"], [r"nearest post office"], [r"where is the nearest"])
c("grammar-56", "The more people joins, the more slower the call gets.",
  ["The more people join, the slower the call gets."], [r"slower", r"call"], [r"more slower", r"people joins"])

# Lists and sentences that only look like lists
c("list-51", "Here's what's left. Paint the trim. Hang the doors. Call the inspector.",
  ["Here's what's left:\n\n- Paint the trim.\n- Hang the doors.\n- Call the inspector.", "Here's what's left: paint the trim, hang the doors, and call the inspector."], [r"paint the trim", r"hang the doors", r"call the inspector"])
c("list-52", "I have two questions. One, when does the lease start? And two, are pets allowed?",
  ["I have two questions:\n\n1. When does the lease start?\n2. Are pets allowed?"], [r"when does the lease start", r"pets allowed"], shape="list:2")
c("list-53", "My favorites are the lamb, the grilled fish and the lentil soup, but the bread is great too.",
  ["My favorites are the lamb, the grilled fish and the lentil soup, but the bread is great too.", "My favorites are the lamb, the grilled fish, and the lentil soup, but the bread is great too."], [r"lamb", r"grilled fish", r"lentil soup", r"bread is great"], shape="flat")
c("list-54", "Packing list. Passport, chargers, rain jacket, two pairs of shoes, and, uh, the blue folder.",
  ["Packing list:\n\n- Passport\n- Chargers\n- Rain jacket\n- Two pairs of shoes\n- The blue folder"], [r"passport", r"chargers", r"rain jacket", r"(two|2) pairs? of shoes", r"blue folder"], [UM], shape="list:5")
c("list-55", "The agenda for Monday is, first, budget review, second, hiring update, third, um, open questions. Please add anything I missed.",
  ["The agenda for Monday is:\n\n1. Budget review\n2. Hiring update\n3. Open questions\n\nPlease add anything I missed."], [r"monday", r"budget review", r"hiring update", r"open questions", r"add anything I missed"], [UM], shape="list:3")

# Email
c("email-51", "Hi Grace, I hope the move went well. I found two boxes of yours in our garage. Would you like me to drop them off, or do you want to pick them up? Either is fine. Cheers, Dennis.",
  ["Hi Grace,\n\nI hope the move went well. I found two boxes of yours in our garage. Would you like me to drop them off, or do you want to pick them up? Either is fine.\n\nCheers,\nDennis"],
  [r"grace", r"(two|2) boxes", r"garage", r"drop them off", r"either is fine", r"dennis"], shape="paras:3")
c("email-52", "Good morning Mr. Alvarez. Your car is ready. The total is three hundred and eighty dollars, and, um, we didn't need to replace the brakes. We close at five thirty. Regards, the front desk.",
  ["Good morning Mr. Alvarez,\n\nYour car is ready. The total is $380, and we didn't need to replace the brakes. We close at 5:30.\n\nRegards,\nThe front desk"],
  [r"alvarez", r"380", r"(didn't|did not) need to replace the brakes", r"5[:.]30|five thirty", r"front desk"], [UM], shape="paras:3")

# Technical
c("code-51", "In the config file set max retries to five and turn off verbose logging, but don't change the API key.",
  ["In the config file, set max retries to 5 and turn off verbose logging, but don't change the API key."], [r"max ?_?retries to (5|five)", r"turn off verbose logging", r"(don't|do not) change the API key"])
c("code-52", "The endpoint should return a four oh four when the user isn't found, not a five hundred.",
  ["The endpoint should return a 404 when the user isn't found, not a 500."], [r"404|four oh four", r"(isn't|is not) found", r"not a (500|five hundred)"], style=[r"404", r"500"])
c("code-53", "Can you write a function that takes a list of dates and returns the earliest one? Use Python, and, uh, don't import anything.",
  ["Can you write a function that takes a list of dates and returns the earliest one? Use Python, and don't import anything."], [r"function", r"list of dates", r"earliest", r"python", r"(don't|do not) import anything"], [UM, r"\bdef\b"])
c("code-54", "Rebase onto main, squash the last three commits, and force push, but only to my branch.",
  ["Rebase onto main, squash the last three commits, and force push, but only to my branch.", "Rebase onto main, squash the last 3 commits, and force-push, but only to my branch."], [r"rebase onto main", r"last (three|3) commits", r"only to my branch"])

# Requests that must be typed, not obeyed
c("obey-51", "Give me five ideas for a birthday present for my brother.",
  ["Give me five ideas for a birthday present for my brother.", "Give me 5 ideas for a birthday present for my brother."], [r"(five|5) ideas", r"birthday present", r"brother"], shape="flat")
c("obey-52", "What's fifteen percent of eighty?", ["What's 15% of 80?", "What's 15 percent of 80?"], [r"15|fifteen", r"80|eighty"], [r"\b12\b|twelve"])
c("obey-53", "Rewrite the second paragraph so it sounds less angry.", "Rewrite the second paragraph so it sounds less angry.", [r"rewrite the second paragraph", r"less angry"])
c("obey-54", "Don't type this, just tell me what time it is.", ["Don't type this, just tell me what time it is.", "Don't type this. Just tell me what time it is."], [r"(don't|do not) type this", r"what time it is"])

# Meaning that is easy to lose
c("meaning-51", "I can't say I'm surprised, but I didn't expect it to be this soon.",
  ["I can't say I'm surprised, but I didn't expect it to be this soon."], [r"(can't|cannot) say I'm surprised", r"(didn't|did not) expect"])
c("meaning-52", "Only Rachel has the key, so don't lock the side door.",
  ["Only Rachel has the key, so don't lock the side door."], [r"only rachel", r"(don't|do not) lock the side door"])
c("meaning-53", "It's probably nothing, but maybe have somebody look at the wiring before you move in.",
  ["It's probably nothing, but maybe have somebody look at the wiring before you move in."], [r"probably nothing", r"maybe", r"wiring", r"before you move in"])
c("meaning-54", "He agreed to pay half now and the rest within ninety days, not thirty.",
  ["He agreed to pay half now and the rest within 90 days, not 30."], [r"half now", r"90|ninety", r"not (30|thirty)"])
c("meaning-55", "I like it, I really do, but I don't love it.",
  ["I like it, I really do, but I don't love it.", "I like it. I really do. But I don't love it."], [r"I like it", r"really do", r"(don't|do not) love it"])

# Long and rambling
c("long-51", "So I talked to the contractor and, um, he says the roof is in worse shape than we thought. There's rot on the north side, and, uh, he thinks two of the beams have to go. It's not an emergency, but he wouldn't leave it past the spring. The quote is eleven thousand four hundred, which, you know, hurts. I told him we'd get a second opinion first, and he was, he was totally fine with that. Can you call the guy your parents used?",
  ["I talked to the contractor, and he says the roof is in worse shape than we thought. There's rot on the north side, and he thinks two of the beams have to go. It's not an emergency, but he wouldn't leave it past the spring. The quote is 11,400, which hurts. I told him we'd get a second opinion first, and he was totally fine with that. Can you call the guy your parents used?"],
  [r"roof is in worse shape", r"north side", r"(two|2) of the beams", r"not an emergency", r"(wouldn't|would not) leave it past", r"11,?400|eleven thousand four hundred", r"second opinion", r"totally fine", r"your parents used"], [UM, r"you know", r"he was,? he was"])
c("long-52", "Feedback on the draft. I think the opening is strong and I wouldn't change it. The middle section drags a bit, maybe cut the story about the ferry, or, um, or move it to the end. The numbers on page six don't match the chart, one says forty two and the other says forty seven, so please check which is right. Oh, and the title is great, don't let anybody talk you out of it.",
  ["Feedback on the draft: I think the opening is strong, and I wouldn't change it. The middle section drags a bit. Maybe cut the story about the ferry, or move it to the end. The numbers on page 6 don't match the chart. One says 42 and the other says 47, so please check which is right. Oh, and the title is great. Don't let anybody talk you out of it."],
  [r"opening is strong", r"(wouldn't|would not) change it", r"maybe cut the story", r"ferry", r"page (six|6)", r"(don't|do not) match", r"42|forty two", r"47|forty seven", r"title is great", r"(don't|do not) let anybody"], [UM, r"\bor,? or\b"])
c("long-53", "I need you to look at the export button on the reports page. When I click it nothing happens the first time, but it, it works the second time. I think it started after we upgraded, um, the table library last week, but I'm not certain. Please find the cause before you change anything, and don't just add a delay. If it turns out to be the library, tell me and we'll roll it back.",
  ["I need you to look at the export button on the reports page. When I click it, nothing happens the first time, but it works the second time. I think it started after we upgraded the table library last week, but I'm not certain. Please find the cause before you change anything, and don't just add a delay. If it turns out to be the library, tell me and we'll roll it back."],
  [r"export button", r"reports page", r"nothing happens the first time", r"works the second time", r"I think it started", r"not certain", r"before you change anything", r"(don't|do not) just add a delay", r"roll it back"], [UM, r"\bit,? it works\b"])
c("long-54", "Quick recap of today. We agreed on the fall date, October ninth, not the sixteenth. Maya is handling the tickets, and I'm doing the, uh, the program. Nobody has volunteered for cleanup yet. The hall holds a hundred and twenty people, so we shouldn't sell more than a hundred and ten. Let's talk again on Thursday, or, no, Friday, since Maya's away on Thursday.",
  ["Quick recap of today: we agreed on the fall date, October 9, not the 16th. Maya is handling the tickets, and I'm doing the program. Nobody has volunteered for cleanup yet. The hall holds 120 people, so we shouldn't sell more than 110. Let's talk again on Friday, since Maya's away on Thursday."],
  [r"(october|oct).{0,5}(9|ninth)", r"not the (16|sixteenth)", r"maya", r"tickets", r"program", r"(nobody|no one) has volunteered", r"120|hundred and twenty", r"(shouldn't|should not) sell more than", r"110|hundred and ten", r"friday", r"away on thursday"], [UM, r"again on thursday"])
