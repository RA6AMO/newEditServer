CREATE TABLE IF NOT EXISTS public.interface_catalog (
    -- id: первичный ключ записи интерфейса
    id BIGSERIAL PRIMARY KEY,
    -- name: человекочитаемое имя интерфейса
    name TEXT NOT NULL,
    -- description: свободное описание интерфейса
    description TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT interface_catalog_name_not_blank_chk
      CHECK (length(btrim(name)) > 0)
);

CREATE INDEX IF NOT EXISTS idx_interface_catalog_name
    ON public.interface_catalog (name);

CREATE INDEX IF NOT EXISTS idx_interface_catalog_soft_delete
    ON public.interface_catalog (is_deleted, deleted_at);

CREATE TABLE IF NOT EXISTS public.object_interface_binding (
    -- id: первичный ключ записи связи объекта и интерфейса
    id BIGSERIAL PRIMARY KEY,
    -- owner_global_id: global_id объекта-владельца из global_object_registry
    owner_global_id BIGINT NOT NULL,
    -- interface_id: ссылка на интерфейс из interface_catalog
    interface_id BIGINT NOT NULL,
    -- role: роль интерфейса на объекте (вход/выход)
    role TEXT NOT NULL,
    -- is_primary: основной интерфейс среди нескольких связей одной роли
    is_primary BOOLEAN NOT NULL DEFAULT true,
    -- notes: комментарий к связи
    notes TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT object_interface_binding_owner_global_id_fk
      FOREIGN KEY (owner_global_id)
      REFERENCES public.global_object_registry(global_id)
      ON DELETE CASCADE,
    CONSTRAINT object_interface_binding_interface_id_fk
      FOREIGN KEY (interface_id)
      REFERENCES public.interface_catalog(id)
      ON DELETE RESTRICT,
    CONSTRAINT object_interface_binding_role_chk
      CHECK (role IN ('in', 'out'))
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_object_interface_binding_active
    ON public.object_interface_binding (
      owner_global_id,
      interface_id,
      role
    )
    WHERE is_deleted = false;

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_owner_global_id
    ON public.object_interface_binding (owner_global_id);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_interface_id
    ON public.object_interface_binding (interface_id);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_role_interface_id
    ON public.object_interface_binding (role, interface_id);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_soft_delete
    ON public.object_interface_binding (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.set_interface_catalog_updated_at()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  NEW.updated_at := now();
  RETURN NEW;
END;
$$;

CREATE OR REPLACE FUNCTION public.set_object_interface_binding_updated_at()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  NEW.updated_at := now();
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_set_interface_catalog_updated_at ON public.interface_catalog;

CREATE TRIGGER trg_set_interface_catalog_updated_at
BEFORE UPDATE ON public.interface_catalog
FOR EACH ROW
EXECUTE FUNCTION public.set_interface_catalog_updated_at();

DROP TRIGGER IF EXISTS trg_set_object_interface_binding_updated_at ON public.object_interface_binding;

CREATE TRIGGER trg_set_object_interface_binding_updated_at
BEFORE UPDATE ON public.object_interface_binding
FOR EACH ROW
EXECUTE FUNCTION public.set_object_interface_binding_updated_at();

DROP FUNCTION IF EXISTS public.find_directly_compatible_objects(BIGINT, TEXT, TEXT);

CREATE OR REPLACE FUNCTION public.find_directly_compatible_objects(
  p_source_global_id BIGINT,
  p_source_role TEXT DEFAULT 'out',
  p_target_role TEXT DEFAULT 'in'
)
RETURNS TABLE (
  source_global_id BIGINT,
  source_binding_id BIGINT,
  matched_interface_id BIGINT,
  matched_interface_name TEXT,
  compatible_global_id BIGINT,
  compatible_binding_id BIGINT,
  compatible_role TEXT
)
LANGUAGE sql
AS $$
  SELECT
    src.owner_global_id AS source_global_id,
    src.id AS source_binding_id,
    src.interface_id AS matched_interface_id,
    i.name AS matched_interface_name,
    dst.owner_global_id AS compatible_global_id,
    dst.id AS compatible_binding_id,
    dst.role AS compatible_role
  FROM public.object_interface_binding src
  JOIN public.interface_catalog i
    ON i.id = src.interface_id
   AND i.is_deleted = false
  JOIN public.object_interface_binding dst
    ON dst.interface_id = src.interface_id
   AND dst.role = p_target_role
   AND dst.owner_global_id <> src.owner_global_id
   AND dst.is_deleted = false
  WHERE src.owner_global_id = p_source_global_id
    AND src.role = p_source_role
    AND src.is_deleted = false
  ORDER BY dst.owner_global_id, dst.id;
$$;
