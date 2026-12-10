#pragma once

typedef struct { const char *label, *prompt; } Prompt;
typedef struct { const char *label; Prompt tools[9]; } PromptMenu;

/* Add another menu here to assign the next Shift+number shortcut. */
enum { AnswerLengthMenu = 8 };

static const PromptMenu prompt_menus[] = {
    {"Algebra", {{"Solve", "Solve _ for x. Show the steps."},
        {"Factorise", "Factorise _."}, {"Expand", "Expand _."},
        {"Simplify", "Simplify _."}, {"Complete the square", "Complete the square for _."},
        {"Rearrange", "Rearrange _ to make _ the subject."},
        {"Simultaneous equations", "Solve these simultaneous equations: _."},
        {"Inequality", "Solve the inequality _."}, {"Partial fractions", "Express _ in partial fractions."}}},
    {"Calculus", {{"Differentiate", "Differentiate _ with respect to x."},
        {"Gradient", "Find the gradient of _ at x = _."},
        {"Integrate", "Find the indefinite integral of _ with respect to x."},
        {"Definite integral", "Integrate _ from x = _ to x = _."},
        {"Stationary points", "Find and classify the stationary points of _."},
        {"Product or quotient rule", "Differentiate _ and show which rule applies."},
        {"Integration by parts", "Integrate _ by parts."},
        {"Differential equation", "Solve _ given initial condition _."}}},
    {"Probability", {{"Binomial probability", "Find P(X _) for X ~ Bin(_, _)."},
        {"Normal probability", "Find P(X _) for X ~ N(_, _), using variance."},
        {"Conditional probability", "Find P(_ given _) using _."},
        {"Combinations", "Calculate _ choose _ and explain."},
        {"Permutations", "Count ordered selections of _ from _ items."},
        {"Insert nCr", "nCr(_, _)"}, {"Insert nPr", "nPr(_, _)"},
        {"Insert factorial", "_!"}, {"Insert binomial", "P(X _), X ~ Bin(_, _)"}}},
    {"Statistics", {{"Summary statistics", "Find mean, median and spread for _."},
        {"Interpret distribution", "Interpret this distribution: _."},
        {"Correlation", "Explain the correlation in _."},
        {"Hypothesis test", "Use _ to test _ at significance level _."}}},
    {"Trigonometry", {{"Solve trig equation", "Solve _ over the interval _."},
        {"Simplify identity", "Simplify this trig expression: _."},
        {"Sine rule", "Use the sine rule to find _ given _."},
        {"Cosine rule", "Use the cosine rule to find _ given _."}}},
    {"Sequences and Series", {{"Find nth term", "Find the nth term of _."},
        {"Arithmetic sum", "Sum the first _ terms with first term _ and difference _."},
        {"Geometric sum", "Sum the first _ terms with first term _ and ratio _."},
        {"Sum to infinity", "Find the sum to infinity with first term _ and ratio _."}}},
    {"Geometry", {{"Equation of a line", "Find the equation of the line through _ and _."},
        {"Circle equation", "Find the centre and radius of _."},
        {"Vectors", "Solve this vector problem: _."},
        {"Similarity", "Use similarity to find _ from _."}}},
    {"Mechanics", {{"Constant acceleration", "Find _ using constant acceleration and _."},
        {"Forces", "Draw a force diagram and solve _."},
        {"Projectiles", "Find _ for the projectile with _."},
        {"Moments", "Use moments to solve _."}}},
    [AnswerLengthMenu] = {"Answer length", {{"Short", ""}, {"Worked steps", ""},
        {"Full explanation", ""}}},
};
