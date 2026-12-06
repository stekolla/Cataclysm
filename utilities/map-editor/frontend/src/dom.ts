export const el = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;
export const input = (id: string) => el<HTMLInputElement>(id);
export const select = (id: string) => el<HTMLSelectElement>(id);
export const area = (id: string) => el<HTMLTextAreaElement>(id);
export const value = (id: string) => el<HTMLInputElement | HTMLSelectElement | HTMLTextAreaElement>(id).value;
export const text = (id: string, value: string) => {
    el(id).textContent = value;
};
export const show = (id: string, visible: boolean) => {
    el(id).hidden = !visible;
};
export const enabled = (id: string, active: boolean) => {
    el<HTMLButtonElement>(id).disabled = !active;
};
export const click = (id: string, action: (event: MouseEvent) => void) => el(id).addEventListener("click", action);
export const onChange = (id: string, action: () => void) => el(id).addEventListener("change", action);
export const onInput = (id: string, action: () => void) => el(id).addEventListener("input", action);
export function onSubmit(id: string, action: (data: FormData) => void) {
    const form = el<HTMLFormElement>(id);
    form.addEventListener("submit", event => {
        event.preventDefault();
        action(new FormData(form));
    });
}
export const create = <K extends keyof HTMLElementTagNameMap>(tag: K, content?: string) => {
    const element = document.createElement(tag);
    if (content !== undefined) element.textContent = content;
    return element;
};
export const option = (name: string, id = name) => new Option(name, id);
export const errMessage = (err: unknown) => err instanceof Error ? err.message : String(err);
export function result(name: string, detail: string, active: boolean, run: () => void) {
    const button = create("button");
    button.className = "result";
    button.type = "button";
    button.setAttribute("aria-current", String(active));
    const content = create("span", name);
    if (detail) content.append(create("small", detail));
    button.append(content);
    button.addEventListener("click", run);
    return button;
}
export const debounce = (fn: () => void) => {
    let timer: ReturnType<typeof setTimeout>;
    return () => {
        clearTimeout(timer);
        timer = setTimeout(fn, 160);
    };
};
