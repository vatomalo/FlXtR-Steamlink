/* Short original exchanges. Each branch is selected by the respondent's
 * humour, independently of their class. A third turn is optional. */
static const char *const som_banter_lines[6][2][3]={
    {{"This road is quiet.","Let's keep it that way.","Quiet sounds good to me."},
     {"This road is quiet.","Don't say that out loud.","Too late. The road heard."}},
    {{"New ground. Stay close.","I'll watch the way back.","Then I'll watch ahead."},
     {"New ground. Stay close.","Are we exploring or lost?","Ask me when we get back."}},
    {{"I caught that one.","Thanks for stepping in.","Keep an eye on each other."},
     {"I caught that one.","Trying to make me look bad?","You were doing fine alone."}},
    {{"I could use a breather.","We can slow down a little.","I'll keep watch."},
     {"I could use a breather.","I'd offer to carry you.","Please finish that sentence."}},
    {{"That's a little better.","Good. Take your time.","We'll stay close."},
     {"That's a little better.","Back to complaining, then?","That's how we know you're well."}},
    {{"I remember the last narrow escape.","We got through it together.","Let's do that again."},
     {"I remember the last narrow escape.","You call that one narrow?","I prefer my escapes much wider."}}
};

/* Optional travel replies in the order of the implemented disciplines. */
static const char *const som_banter_class_reply[]={
    "A good time to check the edge.","Breathe and find your balance.",
    "Quiet feet help.","Even magic needs a rest.",
    "A little peace goes a long way.","Let's leave the shadows to themselves.",
    "The familiars can rest too.","I like the rhythm of our steps.",
    "At least our arms get a rest.","We could take the less obvious path.",
    "A pause is part of the form.","I can see quite far from here.",
    "Keep an eye on the shade.","Silence isn't always ominous.",
    "I can finally sort my tools.","Quiet outside. Quiet inside."
};
