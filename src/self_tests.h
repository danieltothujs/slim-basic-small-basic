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

static int text_input_events;
static void test_text_input(void){text_input_events++;}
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
    V button=builtin("Controls.AddButton",3,(V[]){string("Old"),number(5),number(5)});
    builtin("Controls.SetButtonCaption",2,(V[]){button,string("New")});
    if(strcmp(textof(builtin("Controls.GetButtonCaption",1,&button)),"New"))fatal("button caption test");
    V textbox=builtin("Controls.AddMultiLineTextBox",2,(V[]){number(10),number(30)});
    control_focus=control_index(textbox);Event enter={0};enter.type=0x300;enter.key.keysym.sym=13;controls_event(&enter);
    if(strcmp(controls[control_focus].text,"\n"))fatal("multiline input test");
    event_set(8,test_text_input);Event input={0};input.type=0x303;strcpy(input.text.text,"ár");sd.PushEvent(&input);pump();
    if(text_input_events!=1 || strcmp(textof(property_get("GraphicsWindow.LastText")),"ár"))fatal("text input event test");
    property_set("GraphicsWindow.FontBold",boolean(1));if(!truth(property_get("GraphicsWindow.FontBold")))fatal("bold property test");
    V faded=builtin("Shapes.AddRectangle",2,(V[]){number(10),number(10)});
    if(num(builtin("Shapes.GetOpacity",1,&faded))!=100)fatal("default opacity test");
    builtin("Shapes.SetOpacity",2,(V[]){faded,number(35)});
    if(num(builtin("Shapes.GetOpacity",1,&faded))!=35)fatal("opacity test");
    if(strcmp(textof(builtin("GraphicsWindow.GetPixel",2,(V[]){number(0),number(0)})),"#FF0000"))fatal("get pixel test");
    builtin("Turtle.MoveTo",2,(V[]){number(80),number(70)});
    if(fabs(turtle_x-80)>.001 || fabs(turtle_y-70)>.001)fatal("turtle MoveTo test");
    docs_load_native();if(docs_entry("File.WriteContents")<0)fatal("external documentation test");
    const API *api=lookup(methods,LEN(methods),"File.WriteContents");char *documentation=docs_native_text(api);
    if(!documentation || !strstr(documentation,"Parameters:") || !strstr(documentation,"filePath"))fatal("native parameter documentation test");
    free(documentation);docs_clear();
    rt_done = 1;
    runtime_finish();
    puts("Runtime self-test: OK (values, arrays, colors, pixels, shapes, opacity, animation, controls, multiline, text events, turtle, docs)");
    return 0;
}
