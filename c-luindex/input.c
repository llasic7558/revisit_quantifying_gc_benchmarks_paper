#include "luindex.h"

Document *parse_linedoc_line(const char *line, int doc_id)
{
    if (!line || !*line)
        return NULL;

    const char *tab1 = strchr(line, '\t');
    if (!tab1)
        return NULL;

    const char *tab2 = strchr(tab1 + 1, '\t');
    if (!tab2)
        return NULL;

    Document *doc = TRACKED_MALLOC(sizeof(Document));
    if (!doc)
        return NULL;

    size_t title_len = (size_t)(tab1 - line);
    doc->title = TRACKED_MALLOC(title_len + 1);
    memcpy(doc->title, line, title_len);
    doc->title[title_len] = '\0';

    size_t date_len = (size_t)(tab2 - (tab1 + 1));
    doc->date = TRACKED_MALLOC(date_len + 1);
    memcpy(doc->date, tab1 + 1, date_len);
    doc->date[date_len] = '\0';

    const char *body_start = tab2 + 1;
    size_t body_len = strlen(body_start);
    while (body_len > 0 && (body_start[body_len - 1] == '\n' ||
                            body_start[body_len - 1] == '\r'))
        body_len--;
    doc->body = TRACKED_MALLOC(body_len + 1);
    memcpy(doc->body, body_start, body_len);
    doc->body[body_len] = '\0';

    doc->doc_id = doc_id;
    return doc;
}

void document_free(Document *doc)
{
    if (!doc)
        return;
    TRACKED_FREE(doc->title);
    TRACKED_FREE(doc->date);
    TRACKED_FREE(doc->body);
    TRACKED_FREE(doc);
}
