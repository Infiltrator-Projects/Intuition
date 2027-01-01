// SPDX-License-Identifier: GPL-3.0-or-later
#include <infiltratr/window_host.hpp>
#include <new>

namespace intuition {
void *OpenWindowTagList(const WindowHost *host,const WindowTags *tags) {
    if(!host || host->size!=sizeof(WindowHost) || !tags || !tags->title ||
       !host->create || !host->title || !host->parent || !host->destroyWithParent ||
       !host->modal || !host->resizable || !host->dimensions ||
       tags->width< -1 || tags->height< -1) return nullptr;
    void *window=host->create(tags->app);
    if(!window) return nullptr;
    host->title(window,tags->title);
    if(tags->parent) {
        host->parent(window,tags->parent);
        if(tags->destroyWithParent) host->destroyWithParent(window,true);
    }
    if(tags->modal) host->modal(window,true);
    if(!tags->resizable) host->resizable(window,false);
    host->dimensions(window,tags->width,tags->height);
    return window;
}

struct SystemRequest {
    RequestHost host;
    void *owner,*dialog;
    int count,cancel;
    unsigned refs=1;
    bool started=false;
    Response reply=nullptr;
    void *client=nullptr;
};

SystemRequest *BuildEasyRequestArgs(const RequestHost *host,const EasyRequest *spec) {
    if(!host || host->size!=sizeof(RequestHost) || !spec || !spec->title ||
       !host->create || !host->detail || !host->buttons || !host->show ||
       !host->ask || !host->release) return nullptr;
    int count=0;
    if(spec->buttons) {
        while(spec->buttons[count]) {
            if(count==64 || !*spec->buttons[count]) return nullptr;
            ++count;
        }
        if(spec->cancel<0 || spec->cancel>=count ||
           spec->initial<0 || spec->initial>=count) return nullptr;
    }
    auto *q=new(std::nothrow) SystemRequest{*host,spec->owner,nullptr,count,spec->cancel};
    if(!q) return nullptr;
    q->dialog=host->create(spec->title);
    if(!q->dialog) { delete q; return nullptr; }
    if(spec->detail) host->detail(q->dialog,spec->detail);
    if(count) host->buttons(q->dialog,spec->buttons,spec->cancel,spec->initial);
    return q;
}

void FreeSysRequest(SystemRequest *q) {
    if(!q || --q->refs) return;
    q->host.release(q->dialog);
    delete q;
}

namespace {
void answered(int answer,void *error,void *data) {
    auto *q=static_cast<SystemRequest *>(data);
    // Dismissal and unknown responses must never select a destructive button.
    if(error || answer<0 || answer>=q->count) answer=q->cancel;
    q->reply(answer,error,q->client);
    FreeSysRequest(q);
}
}
bool SysReqHandler(SystemRequest *q,Response reply,void *context) {
    if(!q || q->started || bool(q->count)!=bool(reply)) return false;
    q->started=true;
    if(!q->count) {
        q->host.show(q->dialog,q->owner);
    } else {
        q->reply=reply;
        q->client=context;
        ++q->refs;
        q->host.ask(q->dialog,q->owner,answered,q);
    }
    return true;
}
} // namespace intuition
