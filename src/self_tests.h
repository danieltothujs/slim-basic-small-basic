/* Original runtime regression suite, retained alongside the SDL editor integration tests. */
static int test_events[4];
static void test_down(void) {
    test_events[0]++;
    tick(100);
}

static void test_move(void) {
    test_events[1]++;
    tick(101);
}

static void test_key(void) {
    test_events[2]++;
    tick(102);
}

static void test_up(void) {
    test_events[3]++;
    tick(103);
}

static int runtime_test(void) {
    runtime_init();
    atexit(runtime_cleanup);
    if (sub_depth || num(unary("-", number(- 15))) != 15) fatal("unary test");
    if (num(property_get("Clock.Year")) < 2020) fatal("clock test");
    assign(refvar("removal",(V[]) {
        string("x")
    },
    1), number(3));
    remove_array_value("removal", string("X"));
    if (num(builtin("Array.GetItemCount", 1,(V[]) {
        getvar("removal")
    }))) fatal("array removal test");
    if (num(binary("+", string("12"), number(3))) != 15) fatal("numeric test");
    if (strcmp(textof(binary("+", string("Hi "), string("Anna"))), "Hi Anna")) fatal("string test");
    V keys[] = { string("Rob"), string("Name") };
    assign(refvar("friends", keys, 2), string("Robert"));
    if (strcmp(textof(indexval(indexval(getvar("FRIENDS"), string("rOB")), string("NAME"))), "Robert")) fatal("array test");
    assign(refvar("copy", NULL, 0), getvar("friends"));
    assign(refvar("copy", keys, 2), string("Other"));
    if (strcmp(textof(indexval(indexval(getvar("friends"), keys[0]), keys[1])), "Robert")) fatal("array copy test");
    builtin("Stack.PushValue", 2,(V[]) {
        string("s"), number(42)
    });
    if (num(builtin("Stack.PopValue", 1,(V[]) {
        string("S")
    })) != 42) fatal("stack test");
    property_set("GraphicsWindow.Width", number(320));
    property_set("GraphicsWindow.Height", number(240));
    property_set("GraphicsWindow.BackgroundColor", string("SteelBlue"));
    if (canvas[0] != 0xff4682b4u) fatal("color test");
    property_set("GraphicsWindow.PenColor", string("Red"));
    builtin("GraphicsWindow.DrawLine", 4,(V[]) {
        number(0), number(0), number(10), number(10)
    });
    if (canvas[0] != 0xffff0000u) fatal("line test");
    builtin("GraphicsWindow.FillEllipse", 4,(V[]) {
        number(20), number(20), number(10), number(10)
    });
    if (canvas[25 * gw_w + 25] != brush) fatal("ellipse test");
    V shape = builtin("Shapes.AddRectangle", 2,(V[]) {
        number(20), number(10)
    });
    builtin("Shapes.Move", 3,(V[]) {
        shape, number(30), number(40)
    });
    if (num(builtin("Shapes.GetLeft", 1, & shape)) != 30) fatal("shape test");
    builtin("Shapes.Animate", 4,(V[]) {
        shape, number(50), number(60), number(20)
    });
    delay_ms(45);
    if (fabs(num(builtin("Shapes.GetLeft", 1, & shape)) - 50) > .01) fatal("animation test");
    event_set(0, test_down);
    event_set(1, test_move);
    event_set(2, test_key);
    event_set(3, test_up);
    Event e = { 0 };
    e.type = 0x401;
    e.button.button = 1;
    e.button.x = 71;
    e.button.y = 42;
    sd.PushEvent(& e);
    e = (Event) { 0 };
    e.type = 0x400;
    e.motion.x = 73;
    e.motion.y = 44;
    e.motion.state = 1;
    sd.PushEvent(& e);
    e = (Event) { 0 };
    e.type = 0x300;
    e.key.keysym.sym = 1073741904;
    sd.PushEvent(& e);
    e.type = 0x301;
    sd.PushEvent(& e);
    pump();
    if (test_events[0] != 1 || test_events[1] < 1 || test_events[2] != 1 || test_events[3] != 1 || strcmp(lastkey, "Left") || !mouse_left || mouse_x != 73) fatal("SDL event test");
    property_set("Turtle.Speed", number(10));
    turtle_x = 100;
    turtle_y = 100;
    turtle_angle = 0;
    builtin("Turtle.Move", 1,(V[]) {
        number(20)
    });
    if (turtle_y != 80) fatal("turtle test");
    rt_done = 1;
    runtime_finish();
    puts("Runtime self-test: OK (values, arrays, colors, pixels, shapes, animation, events, turtle)");
    return 0;
}
