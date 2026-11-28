static char slim_executable[PATH_MAX];
/* External UTF-8 documentation. File names are restricted to docs_<language>.json.
 * Search beside the executable first, then the working directory. */
static int docs_language_valid(const char *language) {
    size_t n=strlen(language);if(!n || n>32)return 0;
    for(size_t i=0;i<n;i++)if(!((language[i]>='a'&&language[i]<='z')||(language[i]>='A'&&language[i]<='Z')||(language[i]>='0'&&language[i]<='9')||language[i]=='_'||language[i]=='-'))return 0;
    return 1;
}
static void docs_directory(char *out,size_t cap) {
    char path[PATH_MAX];snprintf(path,sizeof(path),"%s",slim_executable);
    char *slash=strrchr(path,'/'),*back=strrchr(path,'\\');if(back && (!slash || back>slash))slash=back;
    if(slash){*slash=0;size_t n=strlen(path);if(n+6<=cap){memcpy(out,path,n);memcpy(out+n,"/lang",6);if(slim_path_kind(out)==2)return;}}
    snprintf(out,cap,"lang");
}
static char *docs_read(const char *language) {
    if(!docs_language_valid(language))return NULL;
    char directory[PATH_MAX],path[PATH_MAX+64];docs_directory(directory,sizeof(directory));snprintf(path,sizeof(path),"%s/docs_%.32s.json",directory,language);
    return readfile(path);
}

/* A small bounded JSON reader for the optional SDL editor. The browser reads
 * the same file directly. Unknown fields are skipped, so language packs can grow. */
typedef struct { char *text; int type, next; } DocToken;
static DocToken *doc_tokens;
static size_t doc_count,doc_capacity;
static int doc_bad;
static void doc_space(const char **p){while(isspace((unsigned char)**p))(*p)++;}
static int doc_hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
static unsigned doc_scalar(const char **p){unsigned v=0;for(int i=0;i<4;i++){int n=doc_hex(**p);if(n<0){doc_bad=1;return 0;}v=(v<<4)|(unsigned)n;(*p)++;}return v;}
static char *doc_string(const char **p){
    if(**p!='"'){doc_bad=1;return NULL;}(*p)++;const char *scan=*p;while(*scan && *scan!='"'){if(*scan=='\\' && scan[1])scan++;scan++;}size_t cap=(size_t)(scan-*p)+1;char *s=mem(cap),*out=s;
    while(**p && **p!='"' && !doc_bad){unsigned c=(unsigned char)*(*p)++;
        if(c<32){doc_bad=1;break;}if(c!='\\'){*out++=(char)c;continue;}
        c=(unsigned char)*(*p)++;if(!c){doc_bad=1;break;}
        if(c=='n')*out++='\n';else if(c=='r')*out++='\r';else if(c=='t')*out++='\t';else if(c=='b')*out++='\b';else if(c=='f')*out++='\f';
        else if(c=='"'||c=='\\'||c=='/')*out++=(char)c;
        else if(c=='u'){unsigned v=doc_scalar(p);if(v>=0xd800 && v<=0xdbff){if((*p)[0]!='\\'||(*p)[1]!='u'){doc_bad=1;break;}*p+=2;unsigned low=doc_scalar(p);if(low<0xdc00||low>0xdfff){doc_bad=1;break;}v=0x10000+((v-0xd800)<<10)+(low-0xdc00);}else if(v>=0xdc00&&v<=0xdfff){doc_bad=1;break;}
            if(!v){doc_bad=1;break;}if(v<128)*out++=(char)v;else if(v<2048){*out++=(char)(192|(v>>6));*out++=(char)(128|(v&63));}else if(v<65536){*out++=(char)(224|(v>>12));*out++=(char)(128|((v>>6)&63));*out++=(char)(128|(v&63));}else{*out++=(char)(240|(v>>18));*out++=(char)(128|((v>>12)&63));*out++=(char)(128|((v>>6)&63));*out++=(char)(128|(v&63));}}
        else doc_bad=1;
    }if(**p!='"')doc_bad=1;else(*p)++;*out=0;return s;
}
static int doc_parse(const char **p,int depth){
    if(depth>64 || doc_count>100000){doc_bad=1;return -1;}doc_space(p);
    if(doc_count==doc_capacity){doc_capacity=doc_capacity?doc_capacity*2:1024;DocToken *next=realloc(doc_tokens,doc_capacity*sizeof(*next));if(!next)fatal("Out of memory");doc_tokens=next;}
    int at=(int)doc_count++;doc_tokens[at]=(DocToken){0};char c=**p;
    if(c=='"'){doc_tokens[at].type='s';doc_tokens[at].text=doc_string(p);}
    else if(c=='{'||c=='['){doc_tokens[at].type=c;(*p)++;doc_space(p);char close=c=='{'?'}':']';
        while(**p && **p!=close && !doc_bad){if(c=='{'){doc_space(p);if(**p!='"'){doc_bad=1;break;}doc_parse(p,depth+1);doc_space(p);if(**p!=':'){doc_bad=1;break;}(*p)++;}
            doc_parse(p,depth+1);doc_space(p);if(**p==close)break;if(**p!=','){doc_bad=1;break;}(*p)++;doc_space(p);if(**p==close){doc_bad=1;break;}}
        if(**p!=close)doc_bad=1;else(*p)++;
    }else {const char *start=*p;while(**p && !strchr(",]} \r\n\t",**p))(*p)++;size_t n=(size_t)(*p-start);if(!n)doc_bad=1;else {char *literal=mem(n+1);memcpy(literal,start,n);char *end;strtod(literal,&end);if(strcmp(literal,"true")&&strcmp(literal,"false")&&strcmp(literal,"null")&&(end==literal||*end))doc_bad=1;free(literal);}}
    doc_tokens[at].next=(int)doc_count;return at;
}
static int doc_field(int object,const char *name){
    if(object<0 || doc_tokens[object].type!='{')return -1;
    for(int i=object+1;i<doc_tokens[object].next;){int value=i+1;if(doc_tokens[i].text && !strcmp(doc_tokens[i].text,name))return value;i=doc_tokens[value].next;}return -1;
}
static const char *doc_text(int object,const char *name){int i=doc_field(object,name);return i>=0&&doc_tokens[i].text?doc_tokens[i].text:"";}
static void docs_clear(void){for(size_t i=0;i<doc_count;i++)free(doc_tokens[i].text);free(doc_tokens);doc_tokens=NULL;doc_count=doc_capacity=0;}
static void docs_load_native(void){
    docs_clear();
    const char *language=getenv("SLIM_DOC_LANG");char *source=docs_read(language?language:"en");if(!source && language)source=docs_read("en");if(!source)return;
    const char *p=source;doc_bad=0;doc_parse(&p,0);doc_space(&p);if(doc_bad || *p || !doc_count || doc_tokens[0].type!='{')docs_clear();free(source);
}
static int docs_entry(const char *id){
    for(size_t i=0;i<doc_count;i++)if(doc_tokens[i].type=='{'){const char *name=doc_text((int)i,"id");if(*name && eq(name,id))return (int)i;}
    return -1;
}
static const char *doc_label(const char *key,const char *fallback){if(!doc_count)return fallback;int ui=doc_field(0,"ui");const char *value=doc_text(ui,key);return *value?value:fallback;}
static char *docs_native_text(const API *api){
    int at=docs_entry(api->name);if(at<0)return NULL;size_t cap=65536;char *out=mem(cap);size_t n=0;
    const char *signature=doc_text(at,"signature"),*description=doc_text(at,"description"),*returns=doc_text(at,"returns"),*support=doc_text(at,"support");
    n+=(size_t)snprintf(out+n,cap-n,"%s\n\n%s\n",*signature?signature:api->name,description);
    int params=doc_field(at,"parameters");if(n<cap-1024 && params>=0 && doc_tokens[params].type=='['){n+=(size_t)snprintf(out+n,cap-n,"\n%s:\n",doc_label("parameters","Parameters"));for(int i=params+1;i<doc_tokens[params].next && n<cap-1024;i=doc_tokens[i].next)n+=(size_t)snprintf(out+n,cap-n,"%s: %s\n",doc_text(i,"name"),doc_text(i,"description"));}
    if(n<cap-1024 && *returns)n+=(size_t)snprintf(out+n,cap-n,"\n%s: %s\n",doc_label("returns","Returns"),returns);
    if(n<cap-1024 && *support)n+=(size_t)snprintf(out+n,cap-n,"\n%s\n",support);
    int example=doc_field(at,"example");if(n<cap-1024 && example>=0)snprintf(out+n,cap-n,"\n%s:\n%s\n\n%s",doc_label("example","Example"),doc_text(example,"code"),doc_text(example,"explanation"));return out;
}
