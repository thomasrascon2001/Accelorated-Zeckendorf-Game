from tkinter import *
from tkinter.ttk import *
import argparse
import ctypes
import copy
import os
import datetime


# The graph size and whether it borrows ones are command line arguments. For example:
#   python3 GraphColoring.py 20 --borrow
# Everything else is set in the box below. Run it with --help to see the arguments.
parser = argparse.ArgumentParser(
    description="Shows the game graph of the accelerated Zeckendorf game, and colors it with the automatic solver "
                "(see the controls at the bottom of the window and the README).")
parser.add_argument("n", nargs="?", type=int, default=10,
                    help="the number of tokens in the first bin of the initial state, at least 1 (default 10)")
parser.add_argument("--borrow", action="store_true",
                    help="build the graph that borrows ones: every move other than C1 can be made without having the "
                         "ones, so the number of ones can go negative (shown as a negative number), and n is only the "
                         "cutoff for C1. It is solved with infinite n")
args = parser.parse_args()
if args.n < 1:
    parser.error("n has to be at least 1")


path = os.getcwd()
clib = ctypes.CDLL(os.path.join(path, 'clibrary.so'))

# Older builds of clibrary.so do not have the automatic solver, or do not match this file
if not hasattr(clib, "autoVersion") or clib.autoVersion() != 4:
    raise SystemExit("clibrary.so is out of date. Recompile it with: "
                     "g++ -shared -o clibrary.so -fPIC -std=c++17 -pthread GraphStructure.cpp ZeckGame.cpp")


# Edit parameters boxed below to edit the window. The graph size and --borrow are command line arguments.

#############################################################
                                                            #
clib.build(args.n, 1 if args.borrow else 0)                 #
                                                            #
# Geometry variables. A state is shown together with its    #
# effective connections, which fit in 100 pixels up to      #
# about n = 40. Make the buttons wider for larger n.        #
r = 5 # circle radius for base of arrows                    #
buttonWidth  = 100                                          #
buttonHeight = 30                                           #
grid_x       = 120 # grid spacing in x direction of buttons #
grid_y       = 50  # grid spacing in y direction of buttons #
windowWidth  = 1300                                         #
windowHeight = 450                                          #
fontSize     = 8                                            #
                                                            #
# Drawing every arrow at startup makes the GUI slow, so     #
# by default arrows are only drawn as buttons are clicked.  #
# Pressing "a" draws all of them at any time.               #
showAllArrowsOnStart = False                                #
                                                            #
# The color of arrows that are not selected. Selected       #
# arrows are blue.                                          #
arrowColor = "white"                                        #
                                                            #
# Whether the automatic solver (see the controls at the     #
# bottom) starts with every state that has no moves colored #
# losing. False means it has to guess, which is better to   #
# watch, but it can take too long when n is above about 60. #
autoSeedTerminalStates = False                              #
                                                            #
# Whether the automatic solver starts with n treated as an  #
# infinite pool of ones (the general graph), where most     #
# effective connections are infinite. The checkbox at the   #
# bottom changes it. See the README for the two cases.      #
autoInfiniteN = True                                        #
                                                            #
# Whether the automatic solver starts with the exhaustive   #
# search on (only with infinite n): it also guesses states  #
# that no winning state is waiting on, so that it searches  #
# the whole graph instead of ending stuck as soon as there  #
# is nothing targeted left to guess. The checkbox at the    #
# bottom changes it.                                        #
autoExhaustiveSearch = False                                #
                                                            #
#############################################################

# Definitions of clib functions
class Loc(ctypes.Structure):
    _fields_ = [("col", ctypes.c_int), ("row", ctypes.c_int)]

class LocVector(ctypes.Structure):
    _fields_ = [("data", ctypes.POINTER(Loc)),
                ("size", ctypes.c_size_t)]

class State(ctypes.Structure):
    _fields_ = [("bins", ctypes.POINTER(ctypes.c_short)),
                ("size", ctypes.c_size_t),
                ("location", Loc)]

# One step of the automatic solver, as recorded by autoSolve in clibrary.so
class AutoEvent(ctypes.Structure):
    _fields_ = [("kind", ctypes.c_int),
                ("col", ctypes.c_int),
                ("row", ctypes.c_int),
                ("color", ctypes.c_int),
                ("guesses", ctypes.c_int),
                ("reason", ctypes.c_int),
                ("causeCol", ctypes.c_int),
                ("causeRow", ctypes.c_int)]

class AutoEventVector(ctypes.Structure):
    _fields_ = [("data", ctypes.POINTER(AutoEvent)),
                ("size", ctypes.c_size_t)]

# The kinds of steps, in the same order as GraphColorEventType in GraphColor.hpp
EVENT_GUESS, EVENT_COLOR, EVENT_UNCOLOR, EVENT_CONFLICT, EVENT_END_GUESS, EVENT_RESULT = range(6)

# Why a state was colored, in the same order as GraphColorReason in GraphColor.hpp
(REASON_NONE, REASON_ASSUMPTION, REASON_GUESS, REASON_GUESS_REFUTED, REASON_NO_MOVES,
 REASON_CHILD_OF_LOSING, REASON_PARENT_OF_LOSING, REASON_ONLY_CHILD_LEFT,
 REASON_ALL_CHILDREN_WINNING, REASON_NO_LOSING_CHILD) = range(10)

clib.build.argtypes = [ctypes.c_int, ctypes.c_int]
clib.getParents.argtypes = [ctypes.c_int, ctypes.c_int]
clib.getChildren.argtypes = [ctypes.c_int, ctypes.c_int]
clib.columnHeight.argtypes = [ctypes.c_int]
clib.autoSolve.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
clib.autoVersion.restype = ctypes.c_int

clib.getParents.restype = LocVector
clib.getChildren.restype = LocVector
clib.getState.restype = State
clib.columnHeight.restype = ctypes.c_int
clib.autoEvents.restype = AutoEventVector


# Keyboard controlled events
def keyPressed(event):

    # The automatic solver colors the buttons itself, so coloring by hand would conflict
    if autoActive and event.char in ("e", "q", "w", "z"):
        print("Press Reset to stop the automatic solver before coloring by hand")
        return
    
    match event.char:
        case "e":
            giveColor("Green.TButton")
        case "q":
            giveColor("Purple.TButton")
        case "w":
            toggleGuess()
        case "s": # toggle keeping arrows when clicking
            keepArrows.set(not keepArrows.get())
        case "a": # toggle all arrows
            allArrows.set(not allArrows.get())
            toggleAllArrows()
        case "z":
            undo()
        case "c":
            toggleAutoEffectiveConnections()

# Functions related to arrow and oval generation
def deleteArrows():
    global allArrowsShown 

    allArrowsShown = False 

    # Every arrow and oval has the "arrow" tag, so one call removes them all
    canvas.delete("arrow")
    edgeItems.clear()
    for arrowColList in arrows:
        for arrowRowList in arrowColList:
            arrowRowList.clear()
    for ovalColList in ovals:
        for ovalRowList in ovalColList:
            ovalRowList.clear()


def showArrows(col,row,keep):
    # Without "keep arrows", clicking a button erases the arrows of the other buttons first.
    # With all arrows shown there is nothing to erase.
    if not keep and not allArrows.get():
        deleteArrows()

    makeChildArrows(col, row)
    makeParentArrows(col, row)


def toggleAllArrows():
    # The "All arrows" checkbox and the a key
    if allArrows.get():
        showAllArrows()
        # The arrows that were just drawn went on top of the selected button's blue ones
        if selected_button is not None:
            raiseArrows(selected_button[0], selected_button[1])
        return

    deleteArrows()
    # The selected button keeps its arrows, since it was drawn when it was clicked
    if selected_button is not None:
        makeChildArrows(selected_button[0], selected_button[1])
        makeParentArrows(selected_button[0], selected_button[1])
        colorArrows(selected_button[0], selected_button[1])


def showAllArrows():
    global allArrowsShown 

    # Prevents duplicates of arrows due to repeated calls
    if allArrowsShown: 
        return 
    allArrowsShown = True

    timeStart = datetime.datetime.now() # debug
    for col in range(len(buttons)):
        for row in range(len(buttons[col])):
            makeParentArrows(col, row)
    # debug
    timeElapsed = datetime.datetime.now() - timeStart 
    print("showAllArrows took: ", timeElapsed)


def nodeTop(col, row):
    return nodeY[col][row]


def drawEdge(src, dst):
    # Each edge is drawn once. Both of its buttons keep its items, so the edge is
    # highlighted when either one is selected.
    key = (src.col, src.row, dst.col, dst.row)
    if key in edgeItems:
        return

    srcTop = nodeTop(src.col, src.row)
    dstTop = nodeTop(dst.col, dst.row)
    arrowStart_x = src.col*grid_x+buttonWidth/2
    arrowStart_y = srcTop+buttonHeight/2
    if src.col == dst.col:
        arrowEnd_x = dst.col*grid_x+buttonWidth/2
        if srcTop < dstTop: # destination below
            arrowEnd_y = dstTop
        else: # destination above
            arrowEnd_y = dstTop+buttonHeight
    else: # destination to the right
        arrowEnd_x = dst.col*grid_x
        arrowEnd_y = dstTop+buttonHeight/2

    arrow = canvas.create_line(arrowStart_x, arrowStart_y, arrowEnd_x, arrowEnd_y, arrow=LAST, fill=arrowColor, tags="arrow")

    # Oval placement geometry
    A_x = arrowEnd_x - arrowStart_x
    A_y = arrowEnd_y - arrowStart_y

    a_y = buttonHeight*((A_y > 0) - (A_y < 0))/2
    if A_y == 0:
        a_x = buttonWidth/2
    else:
        a_x = A_x*a_y/A_y

    if a_x > buttonWidth/2:
        a_x = buttonWidth/2
        a_y = A_y*a_x/A_x

    circ_x = arrowStart_x + a_x
    circ_y = arrowStart_y + a_y
    oval = canvas.create_oval(circ_x-r, circ_y-r, circ_x+r, circ_y+r, outline=arrowColor, tags="arrow")

    edgeItems[key] = (arrow, oval)
    for end in (src, dst):
        arrows[end.col][end.row].append(arrow)
        ovals[end.col][end.row].append(oval)


def makeChildArrows(col, row): 
    children = clib.getChildren(col, row)
    for i in range(children.size):
        drawEdge(Loc(col, row), children.data[i])


def makeParentArrows(col, row):
    parents = clib.getParents(col, row)
    for i in range(parents.size):
        drawEdge(parents.data[i], Loc(col, row))

# Functions related to styling 
def undo():
    global colorHistory
    global temp_style

    # Stop user from undoing past initial state
    if len(colorHistory) == 0:
        return 
    
    oldColors = colorHistory.pop()
    oldEffCons = effConHistory.pop()

    # Recolor and redisplay previous colors and effective connections
    for state in oldColors:
        buttons[state[0]][state[1]].configure(style=oldColors[state])
    
    # This allows recoloring of a button after undoing without a contradiction.
    # Namely, giveColor() checks temp_style against the style of the selected button 
    # to determine if the user is trying to color a green purple or vice versa;
    # without the below line, coloring green, then undoing, then coloring purple will 
    # throw a contradiction.
    temp_style = buttons[selected_button[0]][selected_button[1]]["style"].removeprefix("BlueText")
    
    for state in oldEffCons:
        buttons[state[0]][state[1]].configure(text=oldEffCons[state])
        if "," not in str(oldEffCons[state]) and oldEffCons[state] != "∞":
            eff_cons[state[0]][state[1]] = int(oldEffCons[state])
        else:
            eff_cons[state[0]][state[1]] = "∞"
    
    print("Undo")


def buttonClickedLambda(col, row):
    return lambda: buttonClicked(col, row)

def buttonClicked(col, row):
    global selected_button
    global temp_style
    global buttonWidth
    global buttonHeight
    global grid_x 
    global grid_y

    # The below line is for debugging
    # print("Button (", buttons[col][row]["text"], ") clicked")

    # Overall, what these conditionals do is as follows:
        # If you select the same button multiple times 
        # consecutively, do nothing. Consider this case 
        # to be user error.
        # If there was a previously selected button when you 
        # clicked, return it to the unselected version of its style, 
        # which is its current style, but without blue text.
        # This always be the case except for first time selecting 
        # a button after running the program.
        # Either way, we then save the clicked button's style as 
        # temp_style and make it selected. 
        # temp_stlye is used heavily in giveColor(), and once in undo()

    if selected_button == [col,row]:
        return
    
    if selected_button != None:
        oldSelectedStyle = buttons[selected_button[0]][selected_button[1]]["style"]
        buttons[selected_button[0]][selected_button[1]].configure(style=oldSelectedStyle.removeprefix("BlueText"))
    
    showArrows(col,row, keepArrows.get())
    colorArrows(col,row)

    temp_style = buttons[col][row]["style"]
    buttons[col][row].configure(style="BlueText"+temp_style)
    selected_button = [col, row]


def raiseArrows(col, row):
    # Selected (blue) arrows are drawn over the other arrows, whatever order they were created in
    for arrow in arrows[col][row]:
        canvas.tag_raise(arrow)
    for oval in ovals[col][row]:
        canvas.tag_raise(oval)
    canvas.tag_raise("highlight")


def colorArrows(col,row):

    if (selected_button != None):
        for arrow in arrows[selected_button[0]][selected_button[1]]:
            canvas.itemconfig(arrow, fill=arrowColor)
        for oval in ovals[selected_button[0]][selected_button[1]]:
            canvas.itemconfig(oval, outline=arrowColor) 

    selected_color = "blue"
    for arrow in arrows[col][row]:
        canvas.itemconfig(arrow, fill=selected_color)
    for oval in ovals[col][row]:
        canvas.itemconfig(oval, outline=selected_color) 
    raiseArrows(col, row)


def giveColorLambda(color):
    return lambda: giveColor(color)

def giveColor(color):
    global selected_button
    global temp_style
    global colorHistory
    global effConHistory

    # If no button has been clicked, or you try to assign a 
    # new color to a colored button, do nothing
    if (temp_style == None or "Light Blue" not in temp_style):
        return
    
    # Save button coloring before recoloring
    colorHistory.append({})
    colorHistory[-1][(selected_button[0], selected_button[1])] = temp_style
    effConHistory.append({})

    # Stop user from coloring already colored button another color
    if (temp_style != "Light Blue.TButton" and color != temp_style):
        buttons[selected_button[0]][selected_button[1]].configure(style="Red.TButton")
        print("Contradiction: Button", bins[selected_button[0]][selected_button[1]], "was", temp_style.replace(".TButton","").lower(), "so it cannot be", color.replace(".TButton","").lower())
        return
    
    # Color selected button
    buttons[selected_button[0]][selected_button[1]].configure(style=color)
    temp_style = color
    
    print("(", len(colorHistory),") Button", bins[selected_button[0]][selected_button[1]], "colored", color.replace(".TButton","").lower())

    if (color == "Green.TButton"):
        updateEffectiveGreen(selected_button[0], selected_button[1])

    stepCounter = 0
    if (color == "Purple.TButton"):

        # Compute effective connections of children of new purple
        removeInfiniteEffConsOfChildren(selected_button[0], selected_button[1])         

        children = clib.getChildren(selected_button[0], selected_button[1])
        for child_iter in range(children.size): 
            child = children.data[child_iter]
            colorGreen(child.col, child.row, stepCounter)

        parents = clib.getParents(selected_button[0], selected_button[1])
        for parent_iter in range(parents.size):  
            parent = parents.data[parent_iter]
            colorGreen(parent.col, parent.row, stepCounter)

        updateEffectivePurple(selected_button[0], selected_button[1])


def colorGreen(col, row, stepCounter):
    # Prevents recoloring green
    if "Green" in buttons[col][row]["style"]:
        return
    # Save child coloring before recoloring
    # colorHistory[-1].append([col, row, buttons[col][row]["style"], None])
    if (col, row) not in colorHistory[-1]:
        colorHistory[-1][(col, row)] = buttons[col][row]["style"]

    stepCounter = stepCounter+1
    if (buttons[col][row]["style"] == "Purple.TButton" or buttons[col][row]["style"] == "GuessPurple.TButton"):
        buttons[col][row].configure(style="Red.TButton")
        print("      (", len(colorHistory),".",stepCounter,") Contradiction: Button", bins[col][row], "was purple")
    else:
        buttons[col][row].configure(style="Green.TButton")
        print("      (", len(colorHistory),".",stepCounter,") Button", bins[col][row], "colored green")

    
def toggleGuess():
    global temp_style
    global colorHistory

    if selected_button == None or temp_style == "Light Blue.TButton": 
        return

    if "Guess" not in temp_style:
        # Save button coloring before recoloring
        colorHistory.append({})
        colorHistory[-1][(selected_button[0], selected_button[1])] = buttons[selected_button[0]][selected_button[1]]["style"]
        effConHistory.append({}) # undo() will iterate through nothing in this case
        buttons[selected_button[0]][selected_button[1]].configure(style="Guess"+temp_style)
        temp_style = "Guess"+temp_style


# Functions related to effective connections 
def updateEffectivePurple(col, row):
    # Make effective connections of parents 0
    parents = clib.getParents(col, row)
    for parent_iter in range(parents.size): 
        parent = parents.data[parent_iter]

        if (col, row) not in effConHistory[-1]:
            effConHistory[-1][(parent.col, parent.row)] = buttons[parent.col][parent.row]["text"]
        buttons[parent.col][parent.row].configure(text=str(0))
        eff_cons[parent.col][parent.row] = 0

    # Compute effective connections of parents of newly green children
    temp_history = copy.deepcopy(colorHistory[-1])
    for state in temp_history:
        if state == (col, row):
            continue
        updateEffectiveGreen(state[0], state[1])


def updateEffectiveGreen(col, row):

    # Decrement effective connections of parents of new green
    parents = clib.getParents(col, row)
    for parent_iter in range(parents.size):
        parent = parents.data[parent_iter]

        if eff_cons[parent.col][parent.row] == 0 or eff_cons[parent.col][parent.row] == "∞":
            continue

        
        if (eff_cons[parent.col][parent.row] == 1):
            print("Contradiction: Button", bins[col][row], "was colored green, lowering the effective connections of button", bins[parent.col][parent.row], "to 0 without a purple child")
            if (parent.col, parent.row) not in colorHistory[-1]:
                colorHistory[-1][(parent.col, parent.row)] = buttons[parent.col][parent.row]["style"]
            buttons[parent.col][parent.row].configure(style="Red.TButton")
            
        eff_cons[parent.col][parent.row] = eff_cons[parent.col][parent.row] - 1
        
        if "Green" in buttons[parent.col][parent.row]["style"] or "Red" in buttons[parent.col][parent.row]["style"] and allChildrenShown(parent.col, parent.row):
            # Save parent text before updating
            if (parent.col, parent.row) not in effConHistory[-1]:
                effConHistory[-1][(parent.col, parent.row)] = buttons[parent.col][parent.row]["text"]
            buttons[parent.col][parent.row].configure(text=str(eff_cons[parent.col][parent.row]))

    # Don't display bins if button has combine on 1 nodes not shown in  
    # particular case generated
    if not allChildrenShown(col, row):
        return
    
    # Save text before updating
    if (col, row) not in effConHistory[-1]:
        effConHistory[-1][(col, row)] = buttons[col][row]["text"]

    buttons[col][row].configure(text=str(eff_cons[col][row]))


def calcEffectiveConnections(col, row):
    
    if eff_cons[col][row] == "∞":
        return "∞"
    
    children = clib.getChildren(col, row)

    effectiveConnections = children.size
    for child_iter in range(children.size):
        child = children.data[child_iter]

        if "Purple" in buttons[child.col][child.row]["style"]:
            effectiveConnections = 0 
            break 
        elif "Green" in buttons[child.col][child.row]["style"]:
            effectiveConnections = effectiveConnections - 1
    
    return effectiveConnections


def removeInfiniteEffConsOfChildren(col, row):
    children = clib.getChildren(col, row)
    for child_iter in range(children.size):
        child = children.data[child_iter]

        # Don't display bins if button has combine on 1 nodes not shown in  
        # particular case generated
        if not allChildrenShown(child.col, child.row): 
            continue

        # If the child is a combine on 0 child, then give it finite effective connections
        if (checkCombineOnZero(col, row, child.col, child.row)):
            eff_cons[child.col][child.row] = None # Allows effective connections to be edited
            eff_cons[child.col][child.row] = calcEffectiveConnections(child.col, child.row)
        # Regardless of the if statement above, since this function is only called on purple 
        # colorings, we display the child's effective connections, because it is green
        if (col, row) not in effConHistory[-1]:
            effConHistory[-1][(child.col, child.row)] = buttons[child.col][child.row]["text"]
        buttons[child.col][child.row].configure(text=str(eff_cons[child.col][child.row]))

        # childSmallestBin = int(bins[child.col][child.row].split(",")[-1:][0])
        # childSecondSmallestBin = int(bins[child.col][child.row].split(",")[-2:][0])


def checkCombineOnZero(parentCol, parentRow, childCol, childRow):

    childSecondSmallestBin = int(bins[childCol][childRow].split(",")[-2:][0])
    currSecondSmallestBin  = int(bins[parentCol][parentRow].split(",")[-2:][0])
    diffSecondSmallest     = childSecondSmallestBin - currSecondSmallestBin

    childSmallestBin = int(bins[childCol][childRow].split(",")[-1:][0])
    currSmallestBin  = int(bins[parentCol][parentRow].split(",")[-1:][0])

    return diffSecondSmallest > 0 and currSmallestBin - childSmallestBin == 2*diffSecondSmallest


def allChildrenShown(col, row):
    # With borrowed ones every state has all of its moves other than C1
    if graphBorrows:
        return True
    secondSmallestBin  = int(bins[col][row].split(",")[-2:][0])
    smallestBin  = int(bins[col][row].split(",")[-1:][0])
    return secondSmallestBin <= smallestBin
        
# Functions related to scrolling
def on_scrolly(*args):
    canvas.yview(*args)

def on_scrollx(*args):
    canvas.xview(*args)

def on_configure(event):
    # When the graph is smaller than the window, pad the scroll region equally on both sides so
    # that the graph is centered instead of pinned to the top left. A larger graph scrolls as usual.
    # The border of the canvas takes some of the width and height that the event reports.
    border = 2 * (int(canvas.cget("borderwidth")) + int(canvas.cget("highlightthickness")))
    left, top, right, bottom = canvas.bbox("all")
    padX = max(0, (event.width - border - (right - left)) / 2)
    padY = max(0, (event.height - border - (bottom - top)) / 2)
    canvas.configure(scrollregion=(left - padX, top - padY, right + padX, bottom + padY))


# Functions related to the automatic solver
# The solver runs inside clibrary.so and records every step it takes. The functions below
# replay those steps one at a time, so that it can be watched at a speed set by the slider.
# Purple states are guessed to be losing, and blue states are guess states.

def autoRate():
    return autoRateOf(speedScale.get())


def autoRateOf(sliderValue):
    # Steps per second, from 1 at the left of the slider to 1000 at the right
    return 10 ** (3 * float(sliderValue) / 100)


def autoSpeedChanged(sliderValue):
    rate = autoRateOf(sliderValue)
    speedLabel.configure(text=(f"{rate:.1f}" if rate < 10 else f"{rate:.0f}") + " steps/s")


def autoStatus(message):
    statusText.set(f"Step {autoIndex}/{len(autoEvents)} | Guess states: {autoGuessCount} | {message}")


def autoChildrenOf(col, row):
    if (col, row) not in autoChildren:
        children = clib.getChildren(col, row)
        autoChildren[(col, row)] = [(children.data[i].col, children.data[i].row) for i in range(children.size)]
    return autoChildren[(col, row)]


def autoParentsOf(col, row):
    if (col, row) not in autoParents:
        parents = clib.getParents(col, row)
        autoParents[(col, row)] = [(parents.data[i].col, parents.data[i].row) for i in range(parents.size)]
    return autoParents[(col, row)]


def autoBinsOf(col, row):
    # The bins as numbers, largest Fibonacci number first. The last two are the ones and the twos.
    if (col, row) not in autoBinNumbers:
        autoBinNumbers[(col, row)] = [int(number) for number in bins[col][row].split(",")]
    return autoBinNumbers[(col, row)]


def autoIsC1(parent, child):
    # A C1 move only turns 2m ones into m twos
    if (parent, child) not in autoC1Cache:
        before, after = autoBinsOf(*parent), autoBinsOf(*child)
        twos = after[-2] - before[-2]
        autoC1Cache[(parent, child)] = (len(before) >= 2 and twos > 0 and after[-1] - before[-1] == -2 * twos
                                        and before[:-2] == after[:-2])
    return autoC1Cache[(parent, child)]


def autoEffectiveConnections(col, row):
    # The number of children that are not winning yet. It is 0 as soon as one of them is
    # losing, because the state then has the losing child that a winning state needs.
    # With infinite n a state has infinitely many children through C1 moves, so the number is
    # only finite (and None is returned for infinity) when the state is reached from a losing
    # state by a C1 move. Every C1 move from it is then a move of that losing state too, so those
    # children are winning and only its other children are left. It also needs at least as many
    # ones as twos, as otherwise some of its children are missing, unless the graph borrows ones,
    # where every state has all of its moves other than C1.
    unsolved = 0
    for child in autoChildrenOf(col, row):
        color = autoColors.get(child)
        if color == "p":
            return 0
        if color is None and not (autoInfiniteActive and autoIsC1((col, row), child)):
            unsolved += 1
    if not autoInfiniteActive:
        return unsolved

    binsHere = autoBinsOf(col, row)
    if graphBorrows or binsHere[-1] >= binsHere[-2]:
        for parent in autoParentsOf(col, row):
            if autoColors.get(parent) == "p" and autoIsC1(parent, (col, row)):
                return unsolved
    return None


def autoPaintText(col, row):
    # A winning state shows its effective connections after its state, or alone, or not at all,
    # depending on the display mode. Every other state shows its state, because it has no effective
    # connections that mean anything yet.
    mode = autoDisplayMode.get()
    text = bins[col][row]
    if mode != "state" and autoColors.get((col, row)) == "g":
        connections = autoEffectiveConnections(col, row)
        number = "\u221e" if connections is None else str(connections)
        text = number if mode == "connections" else f"{bins[col][row]} [{number}]"
    buttons[col][row].configure(text=text)


def autoRefreshEffectiveConnections(col, row):
    # Coloring a state changes its own number, the number of every parent that is winning, and
    # with infinite n the number of its children, which become finite once it is losing
    if autoDisplayMode.get() == "state":
        return
    autoPaintText(col, row)
    for parent in autoParentsOf(col, row):
        if autoColors.get(parent) == "g":
            autoPaintText(*parent)
    if autoInfiniteActive:
        for child in autoChildrenOf(col, row):
            if autoColors.get(child) == "g":
                autoPaintText(*child)


def autoToggleEffectiveConnections():
    # The display mode changed, so every winning state is shown again
    for (col, row), color in list(autoColors.items()):
        if color == "g":
            autoPaintText(col, row)


def toggleAutoEffectiveConnections():
    # The c key: goes to the next display mode, which also works while nothing is running
    modes = ["both", "connections", "state"]
    autoDisplayMode.set(modes[(modes.index(autoDisplayMode.get()) + 1) % len(modes)])
    autoToggleEffectiveConnections()


def autoRingColor(which):
    # The state that was just colored gets a black ring, and the state that made the solver color it an orange one
    return "black" if which == "new" else "orange"


def autoSetHighlight(new, cause):
    # Draws a thick ring around the state that was just colored and around the state that caused it
    # (new and cause are (col, row), or None). The rings are canvas items around the buttons, so they
    # do not depend on the border of a button, and they stay until the next step moves them.
    global autoNew, autoCause

    for item in autoHighlightItems:
        canvas.delete(item)
    autoHighlightItems.clear()
    autoNew, autoCause = new, cause

    for which, state in (("cause", cause), ("new", new)):
        if state is None:
            continue
        x, y = state[0] * grid_x, nodeY[state[0]][state[1]]
        autoHighlightItems.append(canvas.create_rectangle(
            x - 4, y - 4, x + buttonWidth + 4, y + buttonHeight + 4,
            outline=autoRingColor(which), width=6, tags="highlight"))
    canvas.tag_raise("highlight")
    if new is not None:
        autoReveal(new)


def autoReveal(state):
    # Scrolls to a state that is not in view, as the graph is usually larger than the window
    region = [float(number) for number in str(canvas.cget("scrollregion")).split()]
    if len(region) != 4:
        return
    left, top, right, bottom = region
    x, y = state[0] * grid_x, nodeY[state[0]][state[1]]
    viewLeft, viewTop = canvas.canvasx(0), canvas.canvasy(0)
    viewRight, viewBottom = canvas.canvasx(canvas.winfo_width()), canvas.canvasy(canvas.winfo_height())
    if x - 10 < viewLeft or x + buttonWidth + 10 > viewRight:
        canvas.xview_moveto(max(0.0, min(1.0, (x + buttonWidth / 2 - (viewRight - viewLeft) / 2 - left) / (right - left))))
    if y - 10 < viewTop or y + buttonHeight + 10 > viewBottom:
        canvas.yview_moveto(max(0.0, min(1.0, (y + buttonHeight / 2 - (viewBottom - viewTop) / 2 - top) / (bottom - top))))


def autoPaint(col, row):
    # What a button looks like follows from the colors the solver has given the states so far
    color = autoColors.get((col, row))
    if (col, row) == autoConflict:
        buttonStyle = "Red.TButton"
    elif color == "g":
        buttonStyle = "Green.TButton"
    elif color == "p":
        buttonStyle = "Blue.TButton" if (col, row) in autoGuessStates else "Purple.TButton"
    else:
        buttonStyle = "Light Blue.TButton"

    if selected_button == [col, row]:
        buttonStyle = "BlueText" + buttonStyle
    buttons[col][row].configure(style=buttonStyle)


def autoClearColors():
    # Returns every button to the way it looks before anything is colored
    global autoConflict, autoLastConflict, autoGuessCount, selected_button, temp_style

    autoColors.clear()
    autoGuessStates.clear()
    autoConflict = None
    autoLastConflict = None
    autoGuessCount = 0
    autoSetHighlight(None, None)
    autoLogReset()
    for col in range(len(buttons)):
        for row in range(len(buttons[col])):
            buttons[col][row].configure(style="Light Blue.TButton", text=bins[col][row])
            eff_cons[col][row] = "∞"
    colorHistory.clear()
    effConHistory.clear()
    selected_button = None
    temp_style = None


def autoName(col, row):
    # States are named by their bins, which is what the buttons show before they turn green
    return f"[{bins[col][row]}]"


def autoReasonText(reason, causeCol, causeRow, col=-1, row=-1):
    cause = autoName(causeCol, causeRow) if causeCol >= 0 else ""
    if reason == REASON_ASSUMPTION:
        return "Assumed to be losing, to look for a contradiction"
    if reason == REASON_GUESS:
        if cause:
            return (f"Guess. Nothing more could be deduced, and {cause} is winning and needs a losing child, "
                    "so this child is guessed to be losing")
        return "Guess. Nothing more could be deduced, so this state is guessed to be losing"
    if reason == REASON_GUESS_REFUTED:
        return "Guessing it was losing led to a contradiction, so it is winning"
    if reason == REASON_NO_MOVES:
        return "It has no moves, so it is losing"
    if reason == REASON_CHILD_OF_LOSING:
        text = f"{cause} is losing and has a move here, so this state is winning"
        if (autoInfiniteActive and col >= 0 and autoIsC1((causeCol, causeRow), (col, row))
                and autoBinsOf(col, row)[-1] >= autoBinsOf(col, row)[-2]):
            text += (". It was reached by a C1 move, so every C1 move from it is also a move of "
                     f"{cause} and leads to a winning state: its effective connections are now finite")
        return text
    if reason == REASON_PARENT_OF_LOSING:
        return f"It has a move to {cause}, which is losing, so it is winning"
    if reason == REASON_ONLY_CHILD_LEFT:
        return (f"{cause} is winning and needs a losing child, and this is the only child it has left, "
                "so this state is losing")
    if reason == REASON_ALL_CHILDREN_WINNING:
        return "Every move from it leads to a winning state, so it is losing"
    return ""


def autoConflictText(col, row, color, reason, causeCol, causeRow):
    if reason == REASON_NO_LOSING_CHILD:
        return (f"Contradiction: {autoName(col, row)} is winning, but every move from it leads to a "
                "winning state, so it has no losing child")
    current = "winning" if autoColors.get((col, row)) == "g" else "losing"
    demanded = "winning" if chr(color) == "g" else "losing"
    return (f"Contradiction: {autoName(col, row)} is {current}, but it also has to be {demanded}. "
            + autoReasonText(reason, causeCol, causeRow))


# The reasons panel is a numbered list of the states that are colored right now, in the order they
# were colored. Reverting a coloring removes its entry, so the next coloring gets its number back.
def autoLogInsert(text, tag):
    # Lines are separated by newlines with none at the end, because deleting up to the end of a
    # Text widget also removes the newline before it
    logText.configure(state="normal")
    if logText.compare("end-1c", "!=", "1.0"):
        logText.insert("end", "\n")
    logText.insert("end", text, tag)
    logText.configure(state="disabled")
    logText.see("end")


def autoLogDeleteFrom(line):
    logText.configure(state="normal")
    logText.delete("1.0" if line <= 1 else f"{line - 1}.end", "end")
    logText.configure(state="disabled")


def autoLogAdd(col, row, color, reason, causeCol, causeRow):
    autoLog.append((col, row))
    word = "winning" if chr(color) == "g" else "losing"
    tag = "guess" if reason in (REASON_ASSUMPTION, REASON_GUESS) else word
    autoLogInsert(f"{len(autoLog)}. {autoName(col, row)} is {word}: {autoReasonText(reason, causeCol, causeRow, col, row)}", tag)


def autoLogRemove(col, row):
    # A revert always undoes the latest coloring, which is the last entry
    if autoLog and autoLog[-1] == (col, row):
        autoLog.pop()
        autoLogDeleteFrom(len(autoLog) + 1)


def autoLogShowConflict(text):
    # A contradiction is shown after the entries, and is not numbered or kept when the solver moves on
    global autoConflictLine, autoLastConflictText

    autoLogHideConflict()
    autoLastConflictText = text
    autoLogInsert(text, "conflict")
    autoConflictLine = True


def autoLogHideConflict():
    global autoConflictLine

    if autoConflictLine:
        autoLogDeleteFrom(len(autoLog) + 1)
        autoConflictLine = False


def autoLogReset():
    global autoConflictLine, autoLastConflictText

    autoLog.clear()
    autoConflictLine = False
    autoLastConflictText = None
    autoLogDeleteFrom(1)


def autoLogClicked(event):
    # Clicking an entry selects its state, which shows its arrows
    line = int(logText.index(f"@{event.x},{event.y}").split(".")[0])
    if 1 <= line <= len(autoLog):
        buttonClicked(*autoLog[line - 1])
    return "break"


def autoApply(event):
    # Shows one recorded step, and returns a description of it
    global autoConflict, autoLastConflict, autoLastConflictCause, autoGuessCount

    kind, col, row, color, guesses, reason, causeCol, causeRow = event
    autoGuessCount = guesses

    # A contradiction stays highlighted until the solver starts reverting or coloring again
    if kind in (EVENT_GUESS, EVENT_COLOR, EVENT_UNCOLOR):
        autoLogHideConflict()
        if autoConflict is not None:
            old = autoConflict
            autoConflict = None
            autoPaint(*old)

    if kind == EVENT_GUESS:
        autoGuessStates.add((col, row))
        print(f"Guess: state ({col}, {row}) [{bins[col][row]}] guessed purple. Guess states: {guesses}")
        return f"Guessing that ({col}, {row}) is losing"

    if kind == EVENT_COLOR:
        autoColors[(col, row)] = chr(color)
        autoPaint(col, row)
        autoRefreshEffectiveConnections(col, row)
        autoLogAdd(col, row, color, reason, causeCol, causeRow)
        autoSetHighlight((col, row), (causeCol, causeRow) if causeCol >= 0 else None)
        return f"({col}, {row}) is " + ("winning" if chr(color) == "g" else "losing")

    if kind == EVENT_UNCOLOR:
        autoColors.pop((col, row), None)
        autoPaint(col, row)
        autoRefreshEffectiveConnections(col, row)
        autoLogRemove(col, row)
        autoSetHighlight(None, None)
        return "Backtracking"

    if kind == EVENT_CONFLICT:
        autoConflict = (col, row)
        autoLastConflict = autoConflict
        autoLastConflictCause = (causeCol, causeRow) if causeCol >= 0 else None
        autoPaint(col, row)
        autoLogShowConflict(autoConflictText(col, row, color, reason, causeCol, causeRow))
        autoSetHighlight((col, row), autoLastConflictCause)
        return f"Contradiction at ({col}, {row})"

    if kind == EVENT_END_GUESS:
        autoGuessStates.discard((col, row))
        autoPaint(col, row)
        print(f"Contradiction: state ({col}, {row}) [{bins[col][row]}] cannot be purple, "
              f"so it is green and no longer a guess. Guess states: {guesses}")
        return f"({col}, {row}) cannot be losing, so it is winning and no longer a guess"

    # EVENT_RESULT
    if color == 2:
        return ("Gave up: from this state the solver needs too many guesses to finish. "
                "Select another state" + ("" if autoInfiniteActive else ", or set autoSeedTerminalStates to True"))
    if color == 3:
        return (f"Stuck: no contradiction can be derived from ({autoRoot[0]}, {autoRoot[1]}) with infinite n, "
                "so this does not show whether it is winning or losing. The blue states are the open guesses")
    if color == 1:
        # Backtracking can have cleared the last contradiction, so show where it was
        if autoLastConflict is not None:
            autoConflict = autoLastConflict
            autoPaint(*autoConflict)
            autoLogShowConflict(autoLastConflictText)
            autoSetHighlight(autoConflict, autoLastConflictCause)
        return (f"Done: a contradiction was found, so ({autoRoot[0]}, {autoRoot[1]}) is winning"
                + (" with infinite n" if autoInfiniteActive else "") + ". The last contradiction is red")
    return f"Done: no contradiction, so ({autoRoot[0]}, {autoRoot[1]}) is losing"


def autoStep():
    # Shows the next step. Steps that only make sense together are shown at once: all of the
    # reverts of a backtrack, and a guess together with the coloring that makes the guess.
    global autoIndex

    first = autoEvents[autoIndex]
    message = autoApply(first)
    autoIndex += 1
    while autoIndex < len(autoEvents):
        following = autoEvents[autoIndex]
        if first[0] == EVENT_UNCOLOR and following[0] == EVENT_UNCOLOR:
            message = autoApply(following)
            autoIndex += 1
        elif first[0] == EVENT_GUESS and following[0] == EVENT_COLOR and following[1:3] == first[1:3]:
            message = autoApply(following)
            autoIndex += 1
            break
        else:
            break
    autoStatus(message)


def autoBegin():
    # Runs the solver, assuming that the selected state is losing, or the start state if no
    # state is selected. Nothing is shown until it is played.
    global autoActive, autoRoot, autoEvents, autoIndex

    autoRoot = list(selected_button) if selected_button is not None else [0, 0]
    autoActive = True
    autoLoad()


def autoLoad():
    global autoEvents, autoIndex, autoInfiniteActive

    autoClearColors()
    # A graph that borrows ones is only meaningful with infinite n, and the solver uses it either way
    autoInfiniteActive = autoInfinite.get() or graphBorrows
    clib.autoSolve(autoRoot[0], autoRoot[1], 1 if autoSeedTerminalStates else 0, 1 if autoInfiniteActive else 0,
                   1 if autoExhaustive.get() else 0)
    recorded = clib.autoEvents()
    autoEvents = [(recorded.data[i].kind, recorded.data[i].col, recorded.data[i].row,
                   recorded.data[i].color, recorded.data[i].guesses, recorded.data[i].reason,
                   recorded.data[i].causeCol, recorded.data[i].causeRow) for i in range(recorded.size)]
    autoIndex = 0
    print(f"Assuming state ({autoRoot[0]}, {autoRoot[1]}) [{bins[autoRoot[0]][autoRoot[1]]}] is losing. "
          f"The solver took {len(autoEvents)} steps")
    autoStatus("Ready")


def autoTick():
    global autoJob, autoPlaying

    autoJob = None
    if not autoPlaying:
        return

    # Above 50 steps per second a redraw cannot keep up, so several steps are shown at a time
    rate = autoRate()
    delay = 1000 / rate
    steps = 1
    if delay < 20:
        steps = max(1, round(rate * 0.02))
        delay = 20

    for _ in range(steps):
        if autoIndex < len(autoEvents):
            autoStep()

    if autoIndex >= len(autoEvents):
        autoPlaying = False
        playButton.configure(text="Play")
    else:
        autoJob = root.after(int(delay), autoTick)


def autoPause():
    global autoPlaying, autoJob

    autoPlaying = False
    if autoJob is not None:
        root.after_cancel(autoJob)
        autoJob = None
    playButton.configure(text="Play")


def autoPlayPause():
    global autoPlaying

    if autoPlaying:
        autoPause()
        return

    if not autoActive:
        autoBegin()
    elif autoIndex >= len(autoEvents):
        autoLoad() # Played again after finishing, so start over

    autoPlaying = True
    playButton.configure(text="Pause")
    autoTick()


def autoStepOnce():
    autoPause()
    if not autoActive:
        autoBegin()
    if autoIndex < len(autoEvents):
        autoStep()


def autoRestart():
    # Starts the same solve again from the beginning
    autoPause()
    if not autoActive:
        autoBegin()
    else:
        autoLoad()
    autoPlayPause()


def autoReset():
    # Stops the solver and clears the colors, so that the buttons can be colored by hand again
    global autoActive, autoRoot, autoEvents, autoIndex

    autoPause()
    autoClearColors()
    autoActive = False
    autoRoot = None
    autoEvents = []
    autoIndex = 0
    statusText.set("Press Play to assume the selected state (or the start state) is losing")

def autoInfiniteChanged():
    # The solve that is shown was made with the other setting, so start over
    wasActive = autoActive
    autoReset()
    if wasActive:
        statusText.set("Mode changed. Press Play to solve again")


# End functions


# Lists of widgets
buttons = []
button_frames = []
arrows = []
ovals =  []

# Maps (source col, source row, destination col, destination row) to the line and oval
# of the edge between those buttons, so that each edge is only drawn once
edgeItems = {}

# Automatic solver variables
autoActive = False      # True from the first Play until Reset. The buttons cannot be colored by hand then
autoRoot = None         # The state the solver assumes is losing, as [col, row]
autoEvents = []         # The recorded steps of the solve, as (kind, col, row, color, guesses)
autoIndex = 0           # How many of the recorded steps have been shown
autoPlaying = False
autoJob = None          # The pending root.after call that shows the next step
autoColors = {}         # (col, row) -> "g" or "p" for the states colored so far
autoGuessStates = set() # (col, row) of the guess states that are standing
autoGuessCount = 0
autoConflict = None     # (col, row) where a contradiction is being shown
autoLastConflict = None # (col, row) of the most recent contradiction
autoLastConflictCause = None  # (col, row) of the state that caused the most recent contradiction, or None
autoNew = None          # (col, row) of the state that was just colored, which has a black ring
autoCause = None        # (col, row) of the state that caused it, which has an orange ring
autoHighlightItems = [] # The canvas items of those rings
autoChildren = {}       # (col, row) -> its children, looked up once because the graph never changes
autoParents = {}        # (col, row) -> its parents
autoBinNumbers = {}     # (col, row) -> its bins as numbers
autoC1Cache = {}        # ((col, row), (col, row)) -> whether the move between them is a C1 move
autoInfiniteActive = False  # Whether the solve being shown treats n as an infinite pool of ones
autoLog = []            # (col, row) of the states in the reasons panel, in the order they were colored
autoConflictLine = False     # Whether the reasons panel ends with a line about a contradiction
autoLastConflictText = None  # The text of the most recent contradiction


# For undo
colorHistory =  []
effConHistory = []

# Effective connections
eff_cons = [] 

# Strings in bins
bins = []

# Selected button variables
selected_button = None # 1D list of length 2. 0th index is col, 1st index is row
temp_style = None # The style a selected button was before it was selected

# Whether clicking a button keeps the arrows of the other buttons (keepArrows), and whether
# every arrow is shown (allArrows), are checkboxes. They are created with the controls below.

# Create primary window
root = Tk()
root.geometry(str(windowWidth)+"x"+str(windowHeight))
root.configure(background="light grey")

# Panel on the right that says why each state was colored by the automatic solver
logFrame = Frame(root)
logFrame.pack(side="right", fill="y")
Label(logFrame, text="Reasons (click one to select its state)").pack(side="top", anchor="w", padx=4)
logScroll = Scrollbar(logFrame, orient="vertical")
logScroll.pack(side="right", fill="y")
logText = Text(logFrame, width=44, wrap="word", state="disabled", cursor="arrow",
               font=("Helvetica", fontSize + 2), yscrollcommand=logScroll.set)
logText.pack(side="left", fill="y")
logScroll.config(command=logText.yview)
logText.tag_configure("winning", foreground="dark green")
logText.tag_configure("losing", foreground="purple")
logText.tag_configure("guess", foreground="royal blue")
logText.tag_configure("conflict", foreground="red")
logText.bind("<Button-1>", autoLogClicked)

# Create Scrollbar widgets
scrollbary = Scrollbar(root, orient="vertical", command=on_scrolly)
scrollbary.pack(side="right", fill="y")

scrollbarx = Scrollbar(root, orient="horizontal", command=on_scrollx)
scrollbarx.pack(side="bottom", fill="x")

# Controls for the automatic solver and the arrows. They go below the reasons panel too.
controls = Frame(root)
controls.pack(side="bottom", fill="x", before=logFrame)
statusText = StringVar(value="Press Play to assume the selected state (or the start state) is losing")
Label(controls, textvariable=statusText).pack(side="bottom", anchor="w", padx=10)
controlRow = Frame(controls)
controlRow.pack(side="top", fill="x")

playButton = Button(controlRow, text="Play", width=7, command=autoPlayPause)
playButton.pack(side="left", padx=2, pady=2)
Button(controlRow, text="Step", width=7, command=autoStepOnce).pack(side="left", padx=2)
Button(controlRow, text="Restart", width=7, command=autoRestart).pack(side="left", padx=2)
Button(controlRow, text="Reset", width=7, command=autoReset).pack(side="left", padx=2)

Label(controlRow, text="Slow").pack(side="left", padx=(12, 2))
speedLabel = Label(controlRow, text="", width=12)
speedScale = Scale(controlRow, from_=0, to=100, orient="horizontal", length=200, command=autoSpeedChanged)
speedScale.pack(side="left")
Label(controlRow, text="Fast").pack(side="left", padx=2)
speedLabel.pack(side="left")
speedScale.set(40)

# What a winning state shows: its state and its effective connections together (the default), only its
# effective connections, or only its state. The c key goes to the next one.
autoDisplayMode = StringVar(value="both")
Label(controlRow, text="Show:").pack(side="left", padx=(12, 2))
for label, value in (("State + connections", "both"), ("Connections only", "connections"), ("State only", "state")):
    Radiobutton(controlRow, text=label, variable=autoDisplayMode, value=value,
                command=autoToggleEffectiveConnections).pack(side="left", padx=2)

# With infinite n, n is an infinite pool of ones, so most effective connections are infinite.
# Changing it needs a new solve, so the solver is reset.
autoInfinite = BooleanVar(value=autoInfiniteN)
infiniteCheckbox = Checkbutton(controlRow, text="Infinite n", variable=autoInfinite, command=autoInfiniteChanged)
infiniteCheckbox.pack(side="left", padx=4)

# The exhaustive search (only with infinite n) also guesses states that no winning state is waiting
# on, so the whole graph is searched. Changing it needs a new solve, so the solver is reset.
autoExhaustive = BooleanVar(value=autoExhaustiveSearch)
Checkbutton(controlRow, text="Exhaustive search", variable=autoExhaustive, command=autoInfiniteChanged).pack(side="left", padx=4)

# Arrows. Turning "Keep arrows" off makes clicking a button erase the arrows of the other buttons
allArrows = BooleanVar(value=showAllArrowsOnStart)
Checkbutton(controlRow, text="All arrows", variable=allArrows, command=toggleAllArrows).pack(side="left", padx=4)
keepArrows = BooleanVar(value=True)
Checkbutton(controlRow, text="Keep arrows", variable=keepArrows).pack(side="left", padx=4)

# Create a Canvas widget
canvas = Canvas(root, bg="light grey")
canvas.pack(side="top", fill="both", expand=True)

# Configure the Canvas and Scrollbars
canvas.config(yscrollcommand=scrollbary.set)
scrollbary.config(command=on_scrolly)

canvas.config(xscrollcommand=scrollbarx.set)
scrollbarx.config(command=on_scrollx)

canvas.bind("<Configure>", on_configure)

# Define overall theme
style = Style()
style.theme_use("clam")

# Add styles
style.configure('TButton', bordercolor='black', borderwidth=3, font=('Helvetica', fontSize))

colors = ["Light Blue", "Green", "Purple", "Red"]
style.map('TButton',background=[('active',"dark grey")],foreground=[('active','black'),('!disabled',"black")])
for color in colors:

    style.configure(color+".TButton", bordercolor='black', borderwidth=3, font=('Helvetica', fontSize))
    style.map(color+".TButton",background=[("active","dark grey"),("!disabled",color)],foreground=[("active","black"),("!disabled","black")])

    style.configure("Guess"+color+".TButton", bordercolor='black', borderwidth=3, font=('Helvetica', fontSize))
    style.map("Guess"+color+".TButton",background=[("active","dark grey"),("!disabled",color)],foreground=[("active","red"),("!disabled","red")])

    style.configure("BlueText"+color+".TButton", bordercolor='blue', borderwidth=3, font=('Helvetica', fontSize))
    style.map("BlueText"+color+".TButton",background=[("active","dark grey"),("!disabled",color)],foreground=[("active","blue"),("!disabled","blue")])

# Guess states of the automatic solver. They are losing like purple states, but they are blue so
# that they can be told apart. White or yellow text is used because black is hard to read on blue.
for prefix, textColor in [("", "white"), ("Guess", "yellow"), ("BlueText", "yellow")]:
    style.configure(prefix+"Blue.TButton", bordercolor='blue' if prefix == "BlueText" else 'black', borderwidth=3, font=('Helvetica', fontSize))
    style.map(prefix+"Blue.TButton",background=[("active","dark grey"),("!disabled","royal blue")],foreground=[("active","black"),("!disabled",textColor)])


# Make buttons, and arrays for circles and arrows
timeStart = datetime.datetime.now() # debug 

col = -1
while clib.moreStates():
     state = clib.getState()
     
     # Make string with bins
     tempBins = ""
     for i in range(state.size - 1, -1, -1):
         tempBins += str(state.bins[i]) + ","
     tempBins = tempBins[:-1]

     # Add new element for current bin.
     # If we are on a new col, add new list for that col
     if col != state.location.col:
         buttons.append([])
         arrows.append([])
         ovals.append([])
         eff_cons.append([])
         bins.append([])
     col = state.location.col 
     row = state.location.row

     buttons[col].append(Button(canvas, style="Light Blue.TButton", text = tempBins, 
                                command = buttonClickedLambda(col, row), takefocus=True))
     arrows[col].append([])
     ovals[col].append([])
     eff_cons[col].append("∞")
     bins[col].append(tempBins)

# A graph that borrows ones has states with a negative number of ones, which is how it is told apart
# (the solver in clibrary.so does the same). Such a graph is only solved with infinite n.
graphBorrows = any(int(text.split(",")[-1]) < 0 for column in bins for text in column)
if graphBorrows:
    autoInfinite.set(True)
    infiniteCheckbox.state(["disabled"])
    print("This graph borrows ones: states with a negative number of ones are shown with a minus sign, and it is solved with infinite n")
# debug
timeElapsed = datetime.datetime.now() - timeStart 
print("Making arrays took: ", timeElapsed)

# Place buttons. The column of a state (its number of moves) is its x position. A C1 move turns 2m
# ones into m twos and changes nothing else, so the states joined by C1 moves have the same bins above
# the twos. Each such group is a row, which keeps C1 moves in a row (arrows that go straight right).
# The rows are ordered by the sum of the squares of the Fibonacci numbers in those higher bins. Every
# split and every combine increases it (a split of F(i) makes F(i+1) and a smaller one, and
# F(i+1)^2 > 2 F(i)^2, and a combine makes F(i+1), and F(i+1)^2 > F(i)^2 + F(i-1)^2), so every move goes
# up or stays in its row, and no arrow points down. The start state, which has no higher bins, is in
# the bottom row.
timeStart = datetime.datetime.now() # debug

fibonacci = [1, 2]
while len(fibonacci) < 64:
    fibonacci.append(fibonacci[-1] + fibonacci[-2])

def rowKeyOf(text):
    parts = [int(number) for number in text.split(",")]
    higher = tuple(parts[:-2])
    squares = sum(count * fibonacci[len(parts) - 1 - j] ** 2 for j, count in enumerate(higher))
    return (squares, higher)

rowKeys = sorted({rowKeyOf(text) for column in bins for text in column})
rowRankOf = {key: rank for rank, key in enumerate(rowKeys)}
nodeRank = [[rowRankOf[rowKeyOf(text)] for text in column] for column in bins]   # row of every state
rowColumns = [[] for _ in rowKeys]                                                # columns used by each row
for col, column in enumerate(nodeRank):
    for rank in column:
        rowColumns[rank].append(col)
nodeY = [[(len(rowKeys) - 1 - rank) * grid_y for rank in column] for column in nodeRank]

for col in range(len(buttons)):
     for row in range(len(buttons[col])):
     # This is needed to make buttons scrollable
        buttons[col][row].grid(row=0, column=0)
        canvas.create_window((grid_x*col, nodeY[col][row]), window=buttons[col][row], height=buttonHeight, width=buttonWidth, anchor="nw")
# debug
timeElapsed = datetime.datetime.now() - timeStart 
print("Placing buttons took: ", timeElapsed)

# Drawing every arrow adds two canvas items per edge, which makes scrolling very slow for
# large graphs, so arrows are normally only drawn for the buttons that are clicked
allArrowsShown = False
if showAllArrowsOnStart:
    showAllArrows()

# Enables keyboard input
# See keyPressed method for result of inputs
root.bind("<KeyPress>", keyPressed)

# Starts canvas scrolled all the way down
canvas.update_idletasks()
canvas.yview_moveto(1)

root.mainloop()


timeStart = datetime.datetime.now() # debug

clib.deallocate()
# debug
timeElapsed = datetime.datetime.now() - timeStart 
print("clib.deallocate() took: ", timeElapsed)