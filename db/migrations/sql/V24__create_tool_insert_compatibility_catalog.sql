CREATE TABLE IF NOT EXISTS public.tool_insert_compatibility_catalog (
    -- id: первичный ключ записи совместимости
    id BIGSERIAL PRIMARY KEY,

    -- tool_global_id: global_id инструмента/державки из global_object_registry
    tool_global_id BIGINT NOT NULL,
    -- insert_global_id: global_id пластины из global_object_registry
    insert_global_id BIGINT NOT NULL,

    -- tool_object_type / insert_object_type:
    -- дублируются в самой таблице для явной фиксации доменных пар
    -- и автоматически синхронизируются по global_object_registry триггером
    tool_object_type TEXT NOT NULL,
    insert_object_type TEXT NOT NULL,

    -- insert_role: роль пластины в инструменте
    insert_role TEXT NOT NULL DEFAULT 'main',
    -- seat_code: код кармана/посадки или произвольный идентификатор позиции
    seat_code TEXT NULL,
    -- positions_count: количество позиций под данную пластину в рамках совместимости
    positions_count INTEGER NULL,
    -- is_preferred: preferred-совместимость среди альтернатив
    is_preferred BOOLEAN NOT NULL DEFAULT false,
    -- compatibility_source: источник информации о совместимости
    compatibility_source TEXT NULL,
    -- notes: комментарий к совместимости
    notes TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT tool_insert_compatibility_catalog_tool_global_id_fk
      FOREIGN KEY (tool_global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT tool_insert_compatibility_catalog_insert_global_id_fk
      FOREIGN KEY (insert_global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT tool_insert_compatibility_catalog_tool_insert_distinct_chk
      CHECK (tool_global_id <> insert_global_id),
    CONSTRAINT tool_insert_compatibility_catalog_positions_count_positive_chk
      CHECK (positions_count IS NULL OR positions_count > 0),
    CONSTRAINT tool_insert_compatibility_catalog_insert_role_chk
      CHECK (insert_role IN ('main', 'wiper', 'corner', 'center', 'other')),
    CONSTRAINT tool_insert_compatibility_catalog_tool_object_type_chk
      CHECK (
        tool_object_type IN (
          'milling_tool',
          'special_milling_tool',
          'drilling_tool',
          'thread_milling_tool',
          'turning_holder'
        )
      ),
    CONSTRAINT tool_insert_compatibility_catalog_insert_object_type_chk
      CHECK (
        insert_object_type IN (
          'milling_insert',
          'drilling_insert',
          'thread_mill_insert',
          'turning_insert'
        )
      ),
    CONSTRAINT tool_insert_compatibility_catalog_domain_pair_chk
      CHECK (
        (tool_object_type = 'milling_tool' AND insert_object_type = 'milling_insert') OR
        (tool_object_type = 'special_milling_tool' AND insert_object_type = 'milling_insert') OR
        (tool_object_type = 'drilling_tool' AND insert_object_type = 'drilling_insert') OR
        (tool_object_type = 'thread_milling_tool' AND insert_object_type = 'thread_mill_insert') OR
        (tool_object_type = 'turning_holder' AND insert_object_type = 'turning_insert')
      )
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_tool_insert_compatibility_catalog_active
    ON public.tool_insert_compatibility_catalog (
      tool_global_id,
      insert_global_id,
      coalesce(seat_code, ''),
      insert_role
    )
    WHERE is_deleted = false;

CREATE INDEX IF NOT EXISTS idx_tool_insert_compatibility_catalog_tool_global_id
    ON public.tool_insert_compatibility_catalog (tool_global_id);

CREATE INDEX IF NOT EXISTS idx_tool_insert_compatibility_catalog_insert_global_id
    ON public.tool_insert_compatibility_catalog (insert_global_id);

CREATE INDEX IF NOT EXISTS idx_tool_insert_compatibility_catalog_tool_object_type
    ON public.tool_insert_compatibility_catalog (tool_object_type);

CREATE INDEX IF NOT EXISTS idx_tool_insert_compatibility_catalog_insert_object_type
    ON public.tool_insert_compatibility_catalog (insert_object_type);

CREATE INDEX IF NOT EXISTS idx_tool_insert_compatibility_catalog_soft_delete
    ON public.tool_insert_compatibility_catalog (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_tool_insert_compatibility_catalog_object_types()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
DECLARE
  v_tool_object_type TEXT;
  v_insert_object_type TEXT;
BEGIN
  SELECT gor.object_type
    INTO v_tool_object_type
    FROM public.global_object_registry gor
   WHERE gor.global_id = NEW.tool_global_id;

  SELECT gor.object_type
    INTO v_insert_object_type
    FROM public.global_object_registry gor
   WHERE gor.global_id = NEW.insert_global_id;

  IF v_tool_object_type IS NULL THEN
    RAISE EXCEPTION 'tool_global_id % is not registered in global_object_registry', NEW.tool_global_id;
  END IF;

  IF v_insert_object_type IS NULL THEN
    RAISE EXCEPTION 'insert_global_id % is not registered in global_object_registry', NEW.insert_global_id;
  END IF;

  NEW.tool_object_type := v_tool_object_type;
  NEW.insert_object_type := v_insert_object_type;

  RETURN NEW;
END;
$$;

CREATE OR REPLACE FUNCTION public.set_tool_insert_compatibility_catalog_updated_at()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  NEW.updated_at := now();
  RETURN NEW;
END;
$$;

CREATE OR REPLACE FUNCTION public.refresh_compatible_insert_total_count(p_tool_global_id BIGINT)
RETURNS VOID
LANGUAGE plpgsql
AS $$
DECLARE
  v_object_type TEXT;
  v_object_id BIGINT;
  v_count BIGINT;
BEGIN
  IF p_tool_global_id IS NULL THEN
    RETURN;
  END IF;

  SELECT gor.object_type, gor.object_id
    INTO v_object_type, v_object_id
    FROM public.global_object_registry gor
   WHERE gor.global_id = p_tool_global_id;

  IF v_object_type IS NULL OR v_object_id IS NULL THEN
    RETURN;
  END IF;

  SELECT COUNT(DISTINCT c.insert_global_id)
    INTO v_count
    FROM public.tool_insert_compatibility_catalog c
   WHERE c.tool_global_id = p_tool_global_id
     AND c.is_deleted = false;

  IF v_object_type = 'milling_tool' THEN
    UPDATE public.milling_tool_catalog
       SET compatible_insert_total_count = v_count
     WHERE id = v_object_id;
  ELSIF v_object_type = 'special_milling_tool' THEN
    UPDATE public.special_milling_tool_catalog
       SET compatible_insert_total_count = v_count
     WHERE id = v_object_id;
  ELSIF v_object_type = 'drilling_tool' THEN
    UPDATE public.drilling_tool_catalog
       SET compatible_insert_total_count = v_count
     WHERE id = v_object_id;
  ELSIF v_object_type = 'thread_milling_tool' THEN
    UPDATE public.thread_milling_tool_catalog
       SET compatible_insert_total_count = v_count
     WHERE id = v_object_id;
  ELSIF v_object_type = 'turning_holder' THEN
    UPDATE public.turning_holder_catalog
       SET compatible_insert_total_count = v_count
     WHERE id = v_object_id;
  END IF;
END;
$$;

CREATE OR REPLACE FUNCTION public.refresh_compatible_tool_total_count(p_insert_global_id BIGINT)
RETURNS VOID
LANGUAGE plpgsql
AS $$
DECLARE
  v_object_type TEXT;
  v_object_id BIGINT;
  v_count BIGINT;
BEGIN
  IF p_insert_global_id IS NULL THEN
    RETURN;
  END IF;

  SELECT gor.object_type, gor.object_id
    INTO v_object_type, v_object_id
    FROM public.global_object_registry gor
   WHERE gor.global_id = p_insert_global_id;

  IF v_object_type IS NULL OR v_object_id IS NULL THEN
    RETURN;
  END IF;

  SELECT COUNT(DISTINCT c.tool_global_id)
    INTO v_count
    FROM public.tool_insert_compatibility_catalog c
   WHERE c.insert_global_id = p_insert_global_id
     AND c.is_deleted = false;

  IF v_object_type = 'milling_insert' THEN
    UPDATE public.milling_insert_catalog
       SET compatible_tool_total_count = v_count
     WHERE id = v_object_id;
  ELSIF v_object_type = 'drilling_insert' THEN
    UPDATE public.drilling_insert_catalog
       SET compatible_tool_total_count = v_count
     WHERE id = v_object_id;
  ELSIF v_object_type = 'thread_mill_insert' THEN
    UPDATE public.thread_mill_insert_catalog
       SET compatible_tool_total_count = v_count
     WHERE id = v_object_id;
  ELSIF v_object_type = 'turning_insert' THEN
    UPDATE public.turning_insert_catalog
       SET compatible_tool_total_count = v_count
     WHERE id = v_object_id;
  END IF;
END;
$$;

CREATE OR REPLACE FUNCTION public.sync_tool_insert_compatibility_catalog_counts()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF TG_OP = 'INSERT' THEN
    PERFORM public.refresh_compatible_insert_total_count(NEW.tool_global_id);
    PERFORM public.refresh_compatible_tool_total_count(NEW.insert_global_id);
    RETURN NEW;
  END IF;

  IF TG_OP = 'UPDATE' THEN
    PERFORM public.refresh_compatible_insert_total_count(OLD.tool_global_id);
    PERFORM public.refresh_compatible_tool_total_count(OLD.insert_global_id);

    IF NEW.tool_global_id IS DISTINCT FROM OLD.tool_global_id THEN
      PERFORM public.refresh_compatible_insert_total_count(NEW.tool_global_id);
    END IF;

    IF NEW.insert_global_id IS DISTINCT FROM OLD.insert_global_id THEN
      PERFORM public.refresh_compatible_tool_total_count(NEW.insert_global_id);
    END IF;

    RETURN NEW;
  END IF;

  IF TG_OP = 'DELETE' THEN
    PERFORM public.refresh_compatible_insert_total_count(OLD.tool_global_id);
    PERFORM public.refresh_compatible_tool_total_count(OLD.insert_global_id);
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_tool_insert_compatibility_catalog_object_types ON public.tool_insert_compatibility_catalog;

CREATE TRIGGER trg_sync_tool_insert_compatibility_catalog_object_types
BEFORE INSERT OR UPDATE OF tool_global_id, insert_global_id
ON public.tool_insert_compatibility_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tool_insert_compatibility_catalog_object_types();

DROP TRIGGER IF EXISTS trg_set_tool_insert_compatibility_catalog_updated_at ON public.tool_insert_compatibility_catalog;

CREATE TRIGGER trg_set_tool_insert_compatibility_catalog_updated_at
BEFORE UPDATE ON public.tool_insert_compatibility_catalog
FOR EACH ROW
EXECUTE FUNCTION public.set_tool_insert_compatibility_catalog_updated_at();

DROP TRIGGER IF EXISTS trg_sync_tool_insert_compatibility_catalog_counts ON public.tool_insert_compatibility_catalog;

CREATE TRIGGER trg_sync_tool_insert_compatibility_catalog_counts
AFTER INSERT OR UPDATE OR DELETE ON public.tool_insert_compatibility_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tool_insert_compatibility_catalog_counts();
